#!/usr/bin/env python3
"""Sprites for the native builds: the sheets native/tools/render_sprites.gd renders from the
game's scenes (assets/sprites/<Folder>/<name>.png, each with a .json beside it), as data for
native/src/sprites.h. The calculator keeps them in its resource pack (resources.py), one sheet
to an entry.

    sprites.py SHEET.png... [--big-endian | --gba] -o OUT

Each sheet is 8 rows, one a direction the sprite is seen from (or one row, "dirs": 1, for a
billboard that looks the same from every side), of square cells; its .json gives the cell's size
in pixels and span in metres, `below` (the rows under the thing's origin, which is on the cell's
middle column), the animations (a name, columns, and ms a column shows), and "blend": "add" for
a sprite that adds its light to what is behind it (a fire). The
sheets in one OUT must agree on all of that. A pixel is drawn where it is at least half covered,
in one of its sheet's 15 colours (RGB565, chosen for that sheet), four bits a pixel.

The output, which native/src/sprites.h reads in place (every offset from its start):

  header     magic, version, sheets, dirs, columns, cell, anims, below, flags (1: added), a pad,
             span (Q16 map units a cell covers up and across)
  anims      first column, columns, and ms a column shows (a loop), for each animation
  sheets     a name of up to 11 characters (the sheet's file name, capitalised: "Bob"), the
             offset of its frame table, and its 16 colours (0 is never drawn)
  frames     for each sheet, dirs x columns offsets of frames, direction after direction
  frame      x0 and w (the columns that have pixels: x0 to x0 + w of the cell), then w offsets
             (16-bit, from the frame's start) of each column's runs: a row, a count, and that
             many colours, two to a byte, the first in the high four bits; a row of 255 ends
             the column

With --gba, the same layout for the GBA's sprite hardware (OBJ, gba/src/sprites_gba.cpp),
little-endian: flags has 2 (FLAG_OBJ), the colours are BGR555, and each frame is the cell at a few
sizes, as OBJ tiles:

  frame      levels and pieces (a byte each) and 2 pad bytes; then for each level, largest
             first: L (the cell scaled to L x L pixels: 120, 64, 32, 16 or 8, none much bigger
             than the cell), its first piece and how many (a byte each) and a pad byte; then the
             pieces: each an OBJ, the shape << 2 | size, w and h (its pixels), a pad byte, x0 and
             y0 (16-bit, signed: where its top left is in the L x L cell), and the offset (32-bit,
             from the frame's start, 4-byte aligned) of its w x h / 64 tiles: 8 x 8 pixels, row
             by row, two to a byte, the first in the low four bits, tiles row by row (the GBA's
             1D mapping). A level with no pixels has no pieces. A level more than 64 pixels
             across or down is cut into pieces of up to 64, 62 apart, so that each overlaps the
             next by two pixels and no gap shows between them on the screen (not a fire's, whose
             light would add twice: fires' cells are too small for it)
"""
import argparse
import json
import struct
import sys

import numpy as np
from PIL import Image

MAGIC = 0x53505232  # "SPR2"
VERSION = 3
FLAG_ADD = 1  # added to what is behind (a fire's glow), not drawn over it
FLAG_OBJ = 2  # frames as the GBA's OBJ tiles (--gba)
UNITS_PER_METRE = 40
# The animations the native builds know, in sprites.h's order. A sheet without one plays its first.
ANIM_NAMES = ["idle", "run", "talk"]
COLOURS = 15


def bgr555(c):
    r, g, b = (int(round(v)) for v in c)
    return (b >> 3) << 10 | (g >> 3) << 5 | r >> 3


# The GBA's OBJ shapes: w, h, shape, size.
OBJ_SHAPES = [(8, 8, 0, 0), (16, 16, 0, 1), (32, 32, 0, 2), (64, 64, 0, 3),
              (16, 8, 1, 0), (32, 8, 1, 1), (32, 16, 1, 2), (64, 32, 1, 3),
              (8, 16, 2, 0), (8, 32, 2, 1), (16, 32, 2, 2), (32, 64, 2, 3)]
OBJ_LEVELS = [120, 64, 32, 16, 8]
OBJ_MAX, OBJ_STEP = 64, 62  # the most an OBJ is across, and pieces apart


def scaled(cell, L):
    """A cell (CELL x CELL x 4, 0-255) at L x L: each pixel the area-weighted cover of the cell's,
    and its colour the covered pixels' average."""
    a = cell[:, :, 3] / 255.0
    def box(x):
        return np.asarray(Image.fromarray(x.astype(np.float32), "F").resize((L, L), Image.BOX))
    cover = box(a)
    rgb = np.stack([box(cell[:, :, k] * a) for k in range(3)], axis=2)
    return rgb / np.maximum(cover, 1e-6)[:, :, None], cover


def obj_frame(cell, pal, added):
    """A cell as the GBA's OBJ tiles at each level (see the docstring)."""
    CELL = cell.shape[0]
    levels = [L for L in OBJ_LEVELS if L <= CELL * 1.5] or [OBJ_LEVELS[-1]]
    level_recs, pieces, datas = [], [], []
    for L in levels:
        rgb, cover = scaled(cell, L)
        drawn = cover >= 0.5
        first = len(pieces)
        if drawn.any():
            d = ((rgb[:, :, None, :] - pal[None, None, :, :]) ** 2).sum(axis=3)
            cidx = np.where(drawn, d.argmin(axis=2) + 1, 0)
            ys, xs = np.where(drawn)
            bx0, by0, bx1, by1 = xs.min(), ys.min(), xs.max() + 1, ys.max() + 1
            assert added is False or (bx1 - bx0 <= OBJ_MAX and by1 - by0 <= OBJ_MAX), "a fire in pieces"

            def starts(a, b):
                return range(a, b, OBJ_STEP) if b - a > OBJ_MAX else [a]
            for py in starts(by0, by1):
                for px in starts(bx0, bx1):
                    # The piece's own pixels: its part of the cell, then the smallest OBJ round them.
                    rx1, ry1 = min(px + OBJ_MAX, bx1), min(py + OBJ_MAX, by1)
                    sub = cidx[py:ry1, px:rx1]
                    if not sub.any():
                        continue
                    sy, sx = np.where(sub)
                    tx0, ty0 = px + sx.min(), py + sy.min()
                    bw, bh = sx.max() - sx.min() + 1, sy.max() - sy.min() + 1
                    w, h, shape, size = min((o for o in OBJ_SHAPES if o[0] >= bw and o[1] >= bh),
                                            key=lambda o: o[0] * o[1])
                    x0, y0 = int(tx0 - (w - bw) // 2), int(ty0 - (h - bh) // 2)
                    idx = np.zeros((h, w), np.uint8)
                    for y in range(h):
                        for x in range(w):
                            cx, cy = x0 + x, y0 + y
                            if px <= cx < rx1 and py <= cy < ry1:
                                idx[y, x] = cidx[cy, cx]
                    tiles = b""
                    for ty in range(0, h, 8):
                        for tx in range(0, w, 8):
                            for y in range(8):
                                row = idx[ty + y, tx:tx + 8]
                                tiles += bytes(int(row[i]) | int(row[i + 1]) << 4 for i in range(0, 8, 2))
                    pieces.append((shape << 2 | size, w, h, x0, y0))
                    datas.append(tiles)
        level_recs.append((L, first, len(pieces) - first))
    at = 4 + 4 * len(level_recs) + 12 * len(pieces)
    out = struct.pack("<BB2x", len(level_recs), len(pieces))
    for L, first, n in level_recs:
        out += struct.pack("<BBBx", L, first, n)
    for (code, w, h, x0, y0), t in zip(pieces, datas):
        out += struct.pack("<BBBxhhI", code, w, h, x0, y0, at)
        at += len(t)
    return out + b"".join(datas)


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
    ap.add_argument("--gba", action="store_true", help="frames as the GBA's OBJ tiles (little-endian)")
    ap.add_argument("-o", "--output", required=True)
    args = ap.parse_args()
    if args.gba and args.big_endian:
        sys.exit("--gba is little-endian")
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
        palettes.append([0] + [(bgr555 if args.gba else rgb565)(c) for c in pal])
        for dr in range(DIRS):
            for c in range(COLUMNS):
                ys, xs = slice(dr * CELL, (dr + 1) * CELL), slice(c * CELL, (c + 1) * CELL)
                if args.gba:
                    frames.append(obj_frame(img[ys, xs], pal, info.get("blend") == "add"))
                else:
                    frames.append(frame(idx[ys, xs], alpha[ys, xs], out, CELL))

    flags = (FLAG_ADD if info.get("blend") == "add" else 0) | (FLAG_OBJ if args.gba else 0)
    head = struct.pack(out + "IIHHHHHHHHi", MAGIC, VERSION, len(names), DIRS, COLUMNS, CELL, len(ANIM_NAMES),
                       info["below"], flags, 0, round(info["span"] * UNITS_PER_METRE * 65536))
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
        body += bytes(-(body_at + len(body)) % (4 if args.gba else 2))
        tables += struct.pack(out + "I", body_at + len(body))
        body += f
    data = head + sheets + tables + body
    open(args.output, "wb").write(data)
    print(f"{args.output}: {len(names)} sheets, {len(frames)} frames, {len(data)} bytes")


if __name__ == "__main__":
    main()
