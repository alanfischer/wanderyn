#!/usr/bin/env python3
"""The soldiers' sprites for the native builds: the sheets native/tools/render_soldiers.gd
renders from the game's soldier (assets/sprites/Soldier/*.png), in a map's palette.

    sprites.py MAP_BLOB SHEET.png... [--big-endian] -o OUT

MAP_BLOB is convert.py's output for the map the sprites are seen in (the island): its palette is
theirs. Each sheet is 8 rows, one a direction the sprite is seen from, of COLUMNS cells of
CELL_W x CELL_H pixels (twice as wide as tall), feet on the bottom row; ANIMS says which columns
are which animation. A pixel is drawn where it is at least half covered, as its nearest colour
in the palette (never 0, the renderer's "undrawn").

The output, which native/src/sprites.h reads in place (every offset from its start):

  header     magic, version, sheets, dirs, columns, cell_w, cell_h, anims, span (Q16 map units
             a cell covers up and across)
  anims      first column, columns, and ms a column shows (a loop), for each animation
  sheets     a name of up to 11 characters (the sheet's file name, capitalised: "Bob") and the
             offset of its frame table
  frames     for each sheet, dirs x columns offsets of frames, direction after direction
  frame      x0 and w (the columns that have pixels: x0 to x0 + w of the cell), then w offsets
             (16-bit, from the frame's start) of each column's runs: a row, a count, that many
             palette indices; a row of 255 ends the column
"""
import argparse
import struct
import sys

import numpy as np
from PIL import Image

MAGIC = 0x53505231  # "SPR1"
VERSION = 1
DIRS = 8
CELL_W, CELL_H = 32, 64
SPAN_METRES = 2.2  # render_soldiers.gd's SPAN
UNITS_PER_METRE = 40
# render_soldiers.gd's ANIMS: name, columns, and ms a column shows.
ANIMS = [("idle", 1, 1000), ("run", 6, 120), ("talk", 3, 250)]
COLUMNS = sum(a[1] for a in ANIMS)
SEC_PALETTE = 10  # convert.py's sections: planes ... vis, then palette
MAP_MAGIC = 0x31424157  # convert.py's


def palette_of(blob):
    for e in "<>":
        magic, version = struct.unpack_from(e + "II", blob, 0)
        if magic == MAP_MAGIC:
            off, count = struct.unpack_from(e + "II", blob, 8 + 8 * SEC_PALETTE)
            bgr = np.frombuffer(blob, dtype=e + "u2", count=256, offset=off).astype(np.int32)
            rgb = np.stack([bgr & 31, (bgr >> 5) & 31, (bgr >> 10) & 31], axis=1) * 255 / 31
            return rgb
    sys.exit("not a map blob")


def frame(cell, pal):
    """A cell (CELL_H x CELL_W RGBA) as a frame's bytes."""
    alpha = cell[:, :, 3] >= 128
    cols = np.where(alpha.any(axis=0))[0]
    if len(cols) == 0:
        return struct.pack("BB", 0, 0)
    x0, x1 = int(cols[0]), int(cols[-1]) + 1
    rgb = cell[:, :, :3].astype(np.float32)
    d = ((rgb[:, :, None, :] - pal[None, None, 1:, :]) ** 2).sum(axis=3)
    idx = d.argmin(axis=2) + 1
    data = []
    for x in range(x0, x1):
        runs, y = b"", 0
        while y < CELL_H:
            if not alpha[y, x]:
                y += 1
                continue
            n = 0
            while y + n < CELL_H and alpha[y + n, x] and n < 254:
                n += 1
            runs += struct.pack("BB", y, n) + bytes(int(i) for i in idx[y:y + n, x])
            y += n
        data.append(runs + b"\xff")
    head = 2 + 2 * (x1 - x0)
    head += head % 2
    offs, at = [], head
    for runs in data:
        offs.append(at)
        at += len(runs)
    return struct.pack("BB", x0, x1 - x0) + b"".join(struct.pack(OUT + "H", o) for o in offs), data, head


def main():
    global OUT
    ap = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    ap.add_argument("map")
    ap.add_argument("sheets", nargs="+")
    ap.add_argument("--big-endian", action="store_true")
    ap.add_argument("-o", "--output", required=True)
    args = ap.parse_args()
    OUT = ">" if args.big_endian else "<"
    pal = palette_of(open(args.map, "rb").read())

    names, frames = [], []
    for path in args.sheets:
        img = np.asarray(Image.open(path).convert("RGBA"))
        if img.shape != (CELL_H * DIRS, CELL_W * COLUMNS, 4):
            sys.exit(f"{path}: expected {CELL_W * COLUMNS} x {CELL_H * DIRS}")
        names.append(path.rsplit("/", 1)[-1].split(".")[0].capitalize())
        for d in range(DIRS):
            for c in range(COLUMNS):
                frames.append(img[d * CELL_H:(d + 1) * CELL_H, c * CELL_W:(c + 1) * CELL_W])

    head = struct.pack(OUT + "IIHHHHHHHHi", MAGIC, VERSION, len(names), DIRS, COLUMNS, CELL_W, CELL_H,
                       len(ANIMS), 0, 0, round(SPAN_METRES * UNITS_PER_METRE * 65536))
    first = 0
    for _, n, ms in ANIMS:
        head += struct.pack(OUT + "BBH", first, n, ms)
        first += n
    table_at = len(head) + 16 * len(names)
    tables = b""
    body_at = table_at + 4 * len(frames)
    body = b""
    sheets = b""
    for s, name in enumerate(names):
        sheets += struct.pack(OUT + "12sI", name.encode("latin1")[:11], table_at + 4 * s * DIRS * COLUMNS)
    for f in frames:
        made = frame(f, pal)
        body += bytes(-(body_at + len(body)) % 2)
        tables += struct.pack(OUT + "I", body_at + len(body))
        if isinstance(made, bytes):
            body += made
        else:
            offs, data, h = made
            body += offs + bytes(h - len(offs)) + b"".join(data)
    out = head + sheets + tables + body
    open(args.output, "wb").write(out)
    print(f"{args.output}: {len(names)} sheets, {len(frames)} frames, {len(out)} bytes")


if __name__ == "__main__":
    main()
