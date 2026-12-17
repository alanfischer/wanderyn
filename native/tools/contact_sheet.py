#!/usr/bin/env python3
"""Tile frames (PPM/PNG) into one labelled PNG: contact_sheet.py OUT.png COLS FRAME..."""
import sys
from PIL import Image, ImageDraw

out, cols, paths = sys.argv[1], int(sys.argv[2]), sys.argv[3:]
ims = [Image.open(p).convert("RGB") for p in paths]
w, h = ims[0].size
rows = (len(ims) + cols - 1) // cols
sheet = Image.new("RGB", (cols * (w + 4), rows * (h + 4)), (40, 40, 40))
d = ImageDraw.Draw(sheet)
for i, im in enumerate(ims):
    x, y = (i % cols) * (w + 4), (i // cols) * (h + 4)
    sheet.paste(im, (x, y))
    d.text((x + 3, y + h - 12), str(i), fill=(255, 255, 0))
sheet.save(out)
