#!/usr/bin/env python3
"""
Packs the ground's close-up textures (shaders/terrain.gdshader) into two texture arrays.

    python3 tools/ground_textures.py DIR

DIR holds each texture's 1K maps from Poly Haven (polyhaven.com, all CC0), as NAME_diff.png,
NAME_nor.png (the OpenGL normals), NAME_disp.png and NAME_rough.png. Writes, a layer below another
in LAYERS' order:

    assets/terrain/ground_albedo.webp   colour, and in alpha how high it stands, for the layers to
                                        meet along their stones and tufts rather than in a fade
    assets/terrain/ground_normal.png    the normal's x and y, and in blue the roughness

Needs numpy and Pillow.
"""

import argparse
from pathlib import Path

import numpy as np
from PIL import Image

OUT = Path(__file__).resolve().parent.parent / "assets" / "terrain"
# In the shader's order. The colour's spread is kept and its mean moved to `mean` (sRGB, 0 to 255),
# so that the layers sit together; `saturation` is the share kept of its own.
LAYERS = [
    ("forrest_ground_01", (104, 112, 62), 0.8),  # turf
    ("forest_ground_04", (112, 96, 74), 0.9),  # soil
    ("mossy_rock", (118, 116, 104), 0.5),  # rock: its lichen's yellow is strong
    ("coast_sand_03", (138, 131, 114), 0.8),  # shingle
]
ALBEDO_SIZE = 1024
NORMAL_SIZE = 512


def grey(path):
    """The first channel, 0 to 1 between its darkest and lightest hundredth."""
    a = np.asarray(Image.open(path)).astype(float)
    a = a if a.ndim == 2 else a[..., 0]
    lo, hi = np.percentile(a, [1, 99])
    return np.clip((a - lo) / (hi - lo), 0, 1)


def resized(a, size):
    im = Image.fromarray(np.clip(np.round(a), 0, 255).astype(np.uint8))
    return np.asarray(im.resize((size, size), Image.LANCZOS))


def main():
    ap = argparse.ArgumentParser(description="Pack the ground's texture arrays")
    ap.add_argument("dir", type=Path)
    src = ap.parse_args().dir
    albedo, normal = [], []
    for name, mean, saturation in LAYERS:
        rgb = np.asarray(Image.open(src / f"{name}_diff.png").convert("RGB")).astype(float)
        luma = rgb @ [0.299, 0.587, 0.114]
        rgb = luma[..., None] + (rgb - luma[..., None]) * saturation
        rgb += np.array(mean) - rgb.mean((0, 1))
        rgba = np.dstack([rgb, grey(src / f"{name}_disp.png") * 254 + 1])  # never 0: WebP drops the colour there
        albedo.append(resized(rgba, ALBEDO_SIZE))
        n = np.asarray(Image.open(src / f"{name}_nor.png").convert("RGB")).astype(float)
        rough = np.asarray(Image.open(src / f"{name}_rough.png").convert("L")).astype(float)
        normal.append(resized(np.dstack([n[..., 0], n[..., 1], rough]), NORMAL_SIZE))
    Image.fromarray(np.vstack(albedo)).save(OUT / "ground_albedo.webp", quality=90, method=6)
    Image.fromarray(np.vstack(normal)).save(OUT / "ground_normal.png", optimize=True)


if __name__ == "__main__":
    main()
