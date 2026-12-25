#!/usr/bin/env python3
"""Surface maps for the desktop build's materials, made from the game's own textures.

The maps' and models' textures are photographs from about 2000, 64 to 256 pixels across, with no
surface detail beyond their colour. This works one out of each, so the stone, wood and metal catch
the moving sun without losing the look they have:

  <name>_normal.png  the relief, as a normal map (Godot's convention: green toward the top)
  <name>_orm.png     ambient occlusion (red), roughness (green), metallic (blue), and for the map
                     textures height (alpha: 255 the surface's face, lower further in, for
                     parallax; never under 8)

The relief is read from the picture: in a photo of a wall the mortar is in shadow and the stones
catch the light, so how much darker a spot is than its surroundings says how far in it sits. Each
texture says which way that runs (light mortar between dark bricks sits in, too), how much relief it
has at what scale, and what it is made of, in SURFACES below. The maps are the texture's size;
a surface with scale 2 gets them at twice it, smoother where the colour is magnified most.

  python3 tools/make_materials.py            # every texture in SURFACES, into assets/materials/
  python3 tools/make_materials.py bricks     # just those named

Needs numpy and Pillow. Reads assets/maps/textures.wad and the models' .bmp files.
"""

import argparse
import struct
import sys
from pathlib import Path

try:
    import numpy as np
    from PIL import Image
except ImportError:
    sys.exit("make_materials.py needs numpy and Pillow: pip install numpy Pillow")

ROOT = Path(__file__).resolve().parent.parent
WAD = ROOT / "assets/maps/textures.wad"
OUT = ROOT / "assets/materials"

# What each surface is. kind picks the defaults in KINDS; anything here overrides them.
#   sink:   +1 where darker means further in (shadowed mortar, cracks), -1 where lighter does
#   relief: how strong the normal map is
#   bands:  how much of the relief comes from fine (a few pixels), medium and coarse detail
#   rough:  roughness, and how much rougher the recesses are than the faces
#   metal:  metallic; "rust" makes it bare where the colour is rust and metal elsewhere
#   occlusion: how much the recesses darken (1 by default; polished stone and metal less)
#   scale:  how many times the texture's size the maps are (1 by default)
KINDS = {
    "stone":  dict(sink=1, relief=2.6, bands=(0.35, 1.0, 0.7), rough=(0.85, 0.12), metal=0.0),
    "brick":  dict(sink=1, relief=2.4, bands=(0.35, 1.0, 0.5), rough=(0.8, 0.15), metal=0.0),
    "wood":   dict(sink=1, relief=1.6, bands=(0.8, 0.7, 0.3), rough=(0.72, 0.15), metal=0.0),
    "marble": dict(sink=1, relief=0.35, bands=(0.6, 0.4, 0.1), rough=(0.22, 0.1), metal=0.0,
                   occlusion=0.15),
    "plaster": dict(sink=1, relief=1.4, bands=(0.6, 0.8, 0.5), rough=(0.9, 0.08), metal=0.0),
    "metal":  dict(sink=1, relief=0.8, bands=(0.7, 0.4, 0.2), rough=(0.45, 0.2), metal=0.85,
                   occlusion=0.5),
    "leather": dict(sink=1, relief=0.9, bands=(0.8, 0.4, 0.1), rough=(0.6, 0.1), metal=0.0),
    "skin":   dict(sink=1, relief=0.6, bands=(0.8, 0.3, 0.0), rough=(0.65, 0.08), metal=0.0),
    "cloth":  dict(sink=1, relief=1.0, bands=(1.0, 0.4, 0.1), rough=(0.9, 0.05), metal=0.0),
}

# The map textures, by their name in textures.wad. Left out: the sky, clip and blackness, which
# nothing sees lit, the stained glass, which the light comes through, and the starfield.
WAD_SURFACES = {
    "barnWood": dict(kind="wood"),
    "laminateWood": dict(kind="wood", relief=1.2),
    "roughWood": dict(kind="wood", relief=1.9),
    "nastyWood": dict(kind="wood", relief=1.4, rough=(0.75, 0.12)),
    "weatheredWood": dict(kind="wood", relief=1.8),
    "woodRoof": dict(kind="wood", relief=2.2, bands=(0.6, 1.0, 0.4)),
    "doorWood": dict(kind="wood", relief=2.0, bands=(0.6, 1.0, 0.4)),
    "crate": dict(kind="wood", relief=2.0, bands=(0.5, 1.0, 0.5)),
    "blueCrate": dict(kind="wood", relief=1.8, rough=(0.6, 0.15)),
    "bricks": dict(kind="brick", sink=-1),
    "rockWall": dict(kind="stone"),
    "crumblyRockWall": dict(kind="stone", relief=3.0),
    "trainStone": dict(kind="stone", relief=3.0),
    "crumblyFloor": dict(kind="plaster"),
    "greenMarble": dict(kind="marble"),
    "marbleTile": dict(kind="marble", relief=0.5, bands=(0.5, 0.6, 0.2)),
    "steel": dict(kind="metal", rough=(0.5, 0.2)),
    "rustyMetal": dict(kind="metal", relief=1.2, metal="rust", rough=(0.55, 0.2)),
}

# The models' own textures, by file name (each model folder keeps its own copy). The ones they
# share with the maps take the map's settings.
MODEL_SURFACES = {
    "patternedSteel": dict(kind="metal", relief=1.0),
    "lightLeather": dict(kind="leather"),
    "explodingBowWood": dict(kind="wood", relief=1.2),
    "bookskin1": dict(kind="leather", relief=0.8),
    "talltorch1": dict(kind="wood", relief=1.2),
    "rockskin1": dict(kind="stone", relief=2.0),
    "rockskin2": dict(kind="stone", relief=2.0),
    "rockskin3": dict(kind="stone", relief=2.0),
    "g_armor1": dict(kind="metal", relief=0.5, rough=(0.35, 0.15), metal=0.75),
    "g_armor2": dict(kind="metal", relief=0.5, rough=(0.35, 0.15), metal=0.75),
    "g_body1": dict(kind="cloth", relief=0.6, rough=(0.8, 0.05)),
    "g_body2": dict(kind="cloth", relief=0.6, rough=(0.8, 0.05)),
    "g_body3": dict(kind="cloth", relief=0.6, rough=(0.8, 0.05)),
    "g_boot1": dict(kind="leather"),
    "glove1a": dict(kind="leather"),
    "pg_body": dict(kind="stone", relief=2.0),
    "pg_head": dict(kind="stone", relief=1.6),
    "pg_arm": dict(kind="stone", relief=2.0),
    "pg_hands": dict(kind="stone", relief=1.6),
    "frogskin1": dict(kind="skin", rough=(0.35, 0.1)),
    "frogskin2": dict(kind="skin", rough=(0.35, 0.1)),
    "darkbody1": dict(kind="skin", rough=(0.5, 0.1)),
    "darkbody2": dict(kind="skin", rough=(0.5, 0.1)),
    "darkbody3": dict(kind="skin", rough=(0.5, 0.1)),
    "darklinghead1": dict(kind="skin", rough=(0.5, 0.1)),
    "darklinghead2": dict(kind="skin", rough=(0.5, 0.1)),
    "darklinghead3": dict(kind="skin", rough=(0.5, 0.1)),
    "gsword_new": dict(kind="metal", relief=0.3, rough=(0.28, 0.1), metal=0.9),
    "g_hiltreg": dict(kind="metal", relief=0.5, rough=(0.35, 0.1), metal=0.8),
    "m_flagpole": dict(kind="metal", relief=0.3, rough=(0.35, 0.1), metal=0.9),
    "barrell": dict(kind="wood", relief=1.0),
    "chestskin1": dict(kind="wood", relief=1.0, rough=(0.6, 0.15)),
    "torchskin": dict(kind="wood", relief=1.0),
    "candleskin1": dict(kind="skin", relief=0.4, rough=(0.45, 0.05)),
    "bell_rock": dict(kind="stone", relief=2.0),
    "rock_sculpture": dict(kind="stone", relief=2.0),
    "terdirt1": dict(kind="plaster", relief=1.6),
    "terwood1": dict(kind="wood", relief=1.2),
}

BANDS = ((0.7, 3.0), (3.0, 10.0), (10.0, 32.0))  # sigma pairs, in source pixels


def read_wad(path):
    """{name: RGB uint8 array} for the plain textures in a WAD3."""
    data = path.read_bytes()
    magic, count, offset = struct.unpack_from("<4sii", data, 0)
    if magic != b"WAD3":
        raise ValueError(f"{path} is not a WAD3")
    out = {}
    for i in range(count):
        pos, _disk, _size, kind, _comp, _p1, _p2, name = struct.unpack_from("<iiibbbb16s", data,
                                                                            offset + 32 * i)
        if kind != 0x43:
            continue
        name = name.split(b"\0")[0].decode("latin1")
        _n, w, h, mip0 = struct.unpack_from("<16sIII", data, pos)
        pixels = np.frombuffer(data, np.uint8, w * h, pos + mip0)
        pal_at = pos + mip0 + w * h + (w * h) // 4 + (w * h) // 16 + (w * h) // 64 + 2
        palette = np.frombuffer(data, np.uint8, 768, pal_at).reshape(256, 3)
        out[name] = palette[pixels].reshape(h, w, 3)
    return out


def find_model_textures():
    """{name: path} for each model texture, one copy of each."""
    found = {}
    for path in sorted((ROOT / "assets/models").glob("*/*.bmp")):
        found.setdefault(path.stem, path)
    return found


def blur(img, sigma):
    """Gaussian blur that wraps at the edges, as the texture tiles."""
    if sigma <= 0:
        return img
    h, w = img.shape
    fy = np.fft.fftfreq(h)[:, None]
    fx = np.fft.fftfreq(w)[None, :]
    kernel = np.exp(-2.0 * (np.pi * sigma) ** 2 * (fx * fx + fy * fy))
    return np.real(np.fft.ifft2(np.fft.fft2(img) * kernel))


def upscale(img, factor):
    """Smooth upscaling that wraps, through the frequency domain (band-limited)."""
    h, w = img.shape
    spec = np.fft.fftshift(np.fft.fft2(img))
    big = np.zeros((h * factor, w * factor), complex)
    y0, x0 = (h * factor - h) // 2, (w * factor - w) // 2
    big[y0:y0 + h, x0:x0 + w] = spec
    return np.real(np.fft.ifft2(np.fft.ifftshift(big))) * factor * factor


def settings(name, table):
    s = dict(KINDS[table[name]["kind"]])
    s.update(table[name])
    return s


def make(rgb, s, parallax=False):
    """normal (uint8 RGB) and orm (uint8 RGB, RGBA with parallax) for one texture, s["scale"]
    times its size."""
    scale = s.get("scale", 1)
    f = rgb.astype(np.float64) / 255.0
    lum = f @ np.array([0.299, 0.587, 0.114])

    # Relief: the darkness of a spot against its surroundings, at three scales.
    height = np.zeros_like(lum)
    for (lo, hi), weight in zip(BANDS, s["bands"]):
        band = blur(lum, lo) - blur(lum, hi)
        height += weight * band / (band.std() + 1e-6)
    height *= s["sink"]
    height /= height.std() + 1e-6

    big = upscale(height, scale)
    # Slopes per source pixel, so relief means the same at any scale.
    dx = (np.roll(big, -1, 1) - np.roll(big, 1, 1)) * 0.5 * scale
    dy = (np.roll(big, -1, 0) - np.roll(big, 1, 0)) * 0.5 * scale
    k = s["relief"] * 0.2
    # Green toward the texture's top: a slope rising downward (+dy) faces up.
    n = np.stack([-dx * k, dy * k, np.ones_like(big)], -1)
    n /= np.linalg.norm(n, axis=-1, keepdims=True)
    normal = np.clip((n * 0.5 + 0.5) * 255.0 + 0.5, 0, 255).astype(np.uint8)

    # Occlusion: recesses against their neighbourhood, and the deepest relief overall.
    cavity = big - blur(big, 3.0 * scale)
    deep = np.minimum(big, 0.0)
    ao = 1.0 + 0.22 * np.minimum(cavity, 0.0) + 0.08 * deep * min(1.0, s["relief"] / 2.0)
    ao = 1.0 - (1.0 - np.clip(ao, 0.45, 1.0)) * s.get("occlusion", 1.0)

    base, spread = s["rough"]
    rough = base + spread * np.clip(-cavity * 0.6 - deep * 0.2, -1.0, 1.0)

    metal = s["metal"]
    if metal == "rust":
        # Rust: orange-brown and saturated. Bare steel shows through grey or blue.
        r, g, b = f[..., 0], f[..., 1], f[..., 2]
        rust = np.clip((r - b) * 4.0 - 0.3, 0.0, 1.0)
        rust = upscale(blur(rust, 0.7), scale).clip(0, 1)
        metallic = 0.8 * (1.0 - rust)
        rough = rough * (1.0 - rust) + 0.9 * rust
    else:
        metallic = np.full_like(big, float(metal))
    channels = [ao, np.clip(rough, 0.04, 1.0), np.clip(metallic, 0.0, 1.0)]
    if parallax:
        # Height: how far in each spot sits, from the face (1) down, as deep as the relief is strong
        # (a stone wall's joints the full range, marble barely any). The top of the relief is the
        # face, so the stones stay where the texture puts them and the joints sink.
        top, bottom = np.percentile(big, 99.0), np.percentile(big, 1.0)
        depth = np.clip((top - big) / (top - bottom + 1e-6), 0.0, 1.0) ** 1.5
        channels.append(1.0 - depth * min(1.0, s["relief"] / 3.0))
    orm = np.clip(np.stack(channels, -1) * 255.0 + 0.5, 0, 255).astype(np.uint8)
    if parallax:
        orm[..., 3] = np.maximum(orm[..., 3], 8)  # Godot's import fixes colours under alpha 0
    return normal, orm


def main():
    ap = argparse.ArgumentParser(description=__doc__.split("\n")[0])
    ap.add_argument("names", nargs="*", help="textures to make (default: all)")
    ap.add_argument("--out", type=Path, default=OUT)
    args = ap.parse_args()

    wad = read_wad(WAD)
    models = find_model_textures()
    jobs = []
    for name in WAD_SURFACES:
        jobs.append((name, wad[name], settings(name, WAD_SURFACES), True))
    for name in MODEL_SURFACES:
        if name in models:
            rgb = np.asarray(Image.open(models[name]).convert("RGB"))
            jobs.append((name, rgb, settings(name, MODEL_SURFACES), False))
        else:
            print(f"  no model texture {name}, skipped")
    if args.names:
        jobs = [j for j in jobs if j[0] in args.names]
    args.out.mkdir(parents=True, exist_ok=True)
    for name, rgb, s, parallax in jobs:
        normal, orm = make(rgb, s, parallax)
        Image.fromarray(normal).save(args.out / f"{name}_normal.png", optimize=True)
        Image.fromarray(orm).save(args.out / f"{name}_orm.png", optimize=True)
        print(f"  {name}: {rgb.shape[1]}x{rgb.shape[0]} -> {normal.shape[1]}x{normal.shape[0]}")


if __name__ == "__main__":
    main()
