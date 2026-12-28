#!/usr/bin/env python3
"""Sprites for the native builds: the sheets native/tools/render_sprites.gd renders from the
game's scenes (assets/sprites/<Folder>/<name>.png, each with a .json beside it), as data for
native/engine/sprites.h. The calculator keeps them in its resource pack (resources.py), one sheet
to an entry.

    sprites.py SHEET.png... [--big-endian] -o OUT

Each sheet is 8 rows, one a direction the sprite is seen from (or one row, "dirs": 1, for a
billboard that looks the same from every side), of square cells; its .json gives the cell's size
in pixels and span in metres, `below` (the rows under the thing's origin, which is on the cell's
middle column), the animations (a name, columns, and ms a column shows), and "blend": "add" for
a sprite that adds its light to what is behind it (a fire), and "screen": true for one drawn on the
screen rather than in the world (a held weapon: its one cell is a square at the view's bottom right,
as tall as the view, or "reach" times as tall, for one that swings further left). The
sheets in one OUT must agree on all of that. A pixel is drawn where it is at least half covered,
in one of its sheet's 15 colours (RGB565, chosen for that sheet), four bits a pixel.

The output, which native/engine/sprites.h reads in place (every offset from its start):

  header     magic, version, sheets, dirs, columns, cell, anims, below, flags (1: added, 2: on the screen), a pad,
             span (Q16 map units a cell covers up and across; on the screen, the reach, Q16)
  anims      first column, columns, and ms a column shows (a loop), for each animation
  sheets     a name of up to 11 characters (the sheet's file name, capitalised: "Bob"), the
             offset of its frame table, and its 16 colours (0 is never drawn)
  frames     for each sheet, dirs x columns offsets of frames, direction after direction
  frame      x0 and w (the columns that have pixels: x0 to x0 + w of the cell), then w offsets
             (16-bit, from the frame's start) of each column's runs: a row, a count, and that
             many colours, two to a byte, the first in the high four bits; a row of 255 ends
             the column
"""
import argparse
import json
import struct
import sys

import numpy as np
from PIL import Image

MAGIC = 0x53505232  # "SPR2"
VERSION = 5  # 4: the darklings' animations; 5: the golem's roar
FLAG_ADD = 1  # added to what is behind (a fire's glow), not drawn over it
FLAG_SCREEN = 2  # on the screen, not in the world: a held weapon, the cell the view's right end
UNITS_PER_METRE = 40
# The animations the native builds know, in sprites.h's order. A sheet without one plays its first.
ANIM_NAMES = ["idle", "run", "talk", "roll", "stand", "attack", "leap", "die", "roar"]
COLOURS = 15


def rgb565(c):
    r, g, b = (int(round(v)) for v in c)
    return (r >> 3) << 11 | (g >> 2) << 5 | b >> 3


def colours_of(img, alpha):
    """The sheet's COLOURS colours: PIL's median cut over its drawn pixels."""
    px = img[alpha][:, :3]
    strip = Image.fromarray(px.reshape(1, -1, 3).astype(np.uint8), "RGB")
    pal = strip.quantize(colors=COLOURS, method=Image.Quantize.MEDIANCUT).getpalette()[:COLOURS * 3]
    pal = np.array(pal, dtype=np.float32).reshape(-1, 3)
    return np.vstack([pal, np.zeros((COLOURS - len(pal), 3), np.float32)]) if len(pal) < COLOURS else pal


def frame(idx, alpha, out, CELL):
    """A cell's palette indices (1 to 15) where alpha, as a frame's bytes."""
    cols = np.where(alpha.any(axis=0))[0]
    if len(cols) == 0:
        return struct.pack("BB", 0, 0)
    x0, x1 = int(cols[0]), int(cols[-1]) + 1
    data = []
    for x in range(x0, x1):
        runs, y = b"", 0
        while y < CELL:
            if not alpha[y, x]:
                y += 1
                continue
            n = 0
            while y + n < CELL and alpha[y + n, x]:
                n += 1
            v = [int(i) for i in idx[y:y + n, x]] + [0]
            runs += struct.pack("BB", y, n) + bytes(v[i] << 4 | v[i + 1] for i in range(0, n, 2))
            y += n
        data.append(runs + b"\xff")
    head = 2 + 2 * (x1 - x0)
    offs, at = b"", head
    for runs in data:
        offs += struct.pack(out + "H", at)
        at += len(runs)
    return struct.pack("BB", x0, x1 - x0) + offs + b"".join(data)


def main():
    ap = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    ap.add_argument("sheets", nargs="+")
    ap.add_argument("--big-endian", action="store_true")
    ap.add_argument("-o", "--output", required=True)
    args = ap.parse_args()
    out = ">" if args.big_endian else "<"

    names, palettes, frames, info = [], [], [], None
    for path in args.sheets:
        meta = json.load(open(path.rsplit(".", 1)[0] + ".json"))
        if info is not None and meta != info:
            sys.exit(f"{path}: its .json differs from the first sheet's")
        info = meta
        CELL = meta["cell"]
        COLUMNS = sum(a[1] for a in meta["anims"])
        DIRS = meta.get("dirs", 8)
        img = np.asarray(Image.open(path).convert("RGBA")).astype(np.float32)
        if img.shape != (CELL * DIRS, CELL * COLUMNS, 4) or CELL > 254:
            sys.exit(f"{path}: expected {CELL * COLUMNS} x {CELL * DIRS}, cells under 255")
        alpha = img[:, :, 3] >= 128
        pal = colours_of(img, alpha)
        d = ((img[:, :, None, :3] - pal[None, None, :, :]) ** 2).sum(axis=3)
        idx = d.argmin(axis=2) + 1
        names.append(path.rsplit("/", 1)[-1].split(".")[0].capitalize())
        palettes.append([0] + [rgb565(c) for c in pal])
        for dr in range(DIRS):
            for c in range(COLUMNS):
                ys, xs = slice(dr * CELL, (dr + 1) * CELL), slice(c * CELL, (c + 1) * CELL)
                frames.append(frame(idx[ys, xs], alpha[ys, xs], out, CELL))

    flags = (FLAG_ADD if info.get("blend") == "add" else 0) | (FLAG_SCREEN if info.get("screen") else 0)
    head = struct.pack(out + "IIHHHHHHHHi", MAGIC, VERSION, len(names), DIRS, COLUMNS, CELL, len(ANIM_NAMES),
                       info["below"], flags, 0,
                       round((info.get("reach", 1.0) if info.get("screen") else info["span"] * UNITS_PER_METRE) * 65536))
    columns = {}
    first = 0
    for name, n, ms in info["anims"]:
        columns[name] = (first, n, ms)
        first += n
    for name in ANIM_NAMES:
        head += struct.pack(out + "BBH", *columns.get(name, columns[info["anims"][0][0]]))
    sheet_size = 16 + 32
    table_at = len(head) + sheet_size * len(names)
    body_at = table_at + 4 * len(frames)
    sheets, tables, body = b"", b"", b""
    for s, name in enumerate(names):
        sheets += struct.pack(out + "12sI", name.encode("latin1")[:11], table_at + 4 * s * DIRS * COLUMNS)
        sheets += struct.pack(out + "16H", *palettes[s])
    for f in frames:
        body += bytes(-(body_at + len(body)) % 2)
        tables += struct.pack(out + "I", body_at + len(body))
        body += f
    data = head + sheets + tables + body
    open(args.output, "wb").write(data)
    print(f"{args.output}: {len(names)} sheets, {len(frames)} frames, {len(data)} bytes")


if __name__ == "__main__":
    main()
