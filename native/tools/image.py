#!/usr/bin/env python3
"""A picture for the native builds' resource pack (native/engine/resources.h): a full-screen still such
as the calculator's credits, scaled to fit SIZE and cut to 16 colours, 4 bits a pixel.

    image.py PICTURE [--size W H] [--big-endian] -o OUT

Layout, in the build's byte order: the magic "IMG1", width and height (16 bits each), the 16
colours (RGB565), then the pixels row by row, two to a byte, the left one in the high half.
"""
import argparse
import struct

from PIL import Image

MAGIC = 0x31474D49  # "IMG1"


def main():
    ap = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    ap.add_argument("picture")
    ap.add_argument("--size", nargs=2, type=int, default=[224, 224], metavar=("W", "H"))
    ap.add_argument("--big-endian", action="store_true")
    ap.add_argument("-o", "--output", required=True)
    args = ap.parse_args()
    out = ">" if args.big_endian else "<"

    im = Image.open(args.picture).convert("RGB")
    w, h = args.size
    im.thumbnail((w, h), Image.LANCZOS)
    w, h = im.size
    w += w % 2  # two pixels to a byte
    q = Image.new("RGB", (w, h))
    q.paste(im, (0, 0))
    q = q.quantize(16, dither=Image.Dither.NONE)
    pal = q.getpalette()[:48] + [0] * max(0, 48 - len(q.getpalette()[:48]))
    colours = [(pal[3 * i] >> 3) << 11 | (pal[3 * i + 1] >> 2) << 5 | pal[3 * i + 2] >> 3 for i in range(16)]
    px = q.tobytes()
    packed = bytes(px[i] << 4 | px[i + 1] for i in range(0, len(px), 2))
    data = struct.pack(out + "IHH16H", MAGIC, w, h, *colours) + packed
    open(args.output, "wb").write(data)


if __name__ == "__main__":
    main()
