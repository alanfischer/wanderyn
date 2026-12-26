#!/usr/bin/env python3
"""
Makes the desktop's sharper stand-ins for the map textures in assets/maps/textures.wad
(scripts/hd_textures.gd swaps them in on Forward+).

    python3 tools/hd_textures.py --scans DIR --esrgan PATH/realesrgan-ncnn-vulkan [NAME ...]

A texture in SCANS is rebuilt from a photo-scanned texture from Poly Haven (polyhaven.com, all
CC0): DIR holds each scan's 2K diffuse map as SCAN_diff_2k.jpg. The scan is repeated to about its
real size over the original's tile (the maps put 6.4 m under a 256-texel tile at scale 1), given
the original's broad colour: its hue, its stains, its dark tops, the shade the lightmaps were baked
against. Only the scan's finer detail is kept, at the original's contrast.

Every other texture is upscaled four times by Real-ESRGAN (github.com/xinntao/Real-ESRGAN, its
ncnn build and the realesrgan-x4plus model, BSD-3). The texture is wrapped around itself before it
goes in, so the result still tiles, and the result's colour is put back to the original's at the
original's own texel size: the upscale adds only finer detail.

No NAME does every texture in TEXTURES. Writes assets/textures_hd/NAME.webp, and the browser's
half-size copy, assets/textures_web/NAME.webp, which the page fetches after it starts (web/build.sh
packs them). --web-only remakes only the copies, from the stand-ins as they are. Needs Pillow and
numpy.
"""

import argparse
import struct
import subprocess
import tempfile
from pathlib import Path

import numpy as np
from PIL import Image, ImageFilter

ROOT = Path(__file__).resolve().parent.parent
WAD = ROOT / "assets" / "maps" / "textures.wad"
OUT = ROOT / "assets" / "textures_hd"
WEB = ROOT / "assets" / "textures_web"
SCALE = 4
PAD = 32  # texels of wrap-around on each side, so the edges are upscaled as the middle is

# The textures the maps show. Not the tool textures (sky, clip, blackness) or space, a photo of
# stars that the cathedral's ceiling shows from far below.
TEXTURES = [
    "rockWall", "crumblyRockWall", "crumblyFloor", "trainStone", "marbleTile", "greenMarble",
    "barnWood", "nastyWood", "roughWood", "weatheredWood", "doorWood", "woodRoof",
    "crate", "blueCrate", "rustyMetal", "steel",
    "stainGlassRose", "~stainglass1", "~stainglass2", "~stainglass3", "~stainglass4", "~stainglass5",
]


# name: (scan, repeats across, repeats down, quarter turns). The repeats put the scan at about its
# real size over the tile at the scale the maps mostly give the texture.
SCANS = {
    "rockWall": ("stone_wall_04", 1, 1, 0),  # 6.4 m tile, 1.7 m scan: stones as big as the original's
    "crumblyRockWall": ("broken_wall", 1, 1, 0),  # 6.4 m, 3.0 m: stones as big as the original's
    "crumblyFloor": ("dirty_concrete", 1, 1, 0),  # 3.2 m, 3.0 m
    "barnWood": ("planks_brown_10", 3, 1, 0),  # 3.2 x 1.3 m (scale 0.5 x 0.2), 1.0 m
    "weatheredWood": ("weathered_brown_planks", 1, 1, 0),  # 3.2 m, 1.8 m
}
# Tried and left to the upscale, as a scan lost what made the original itself: roughWood
# (rough_wood: its knots repeat in a grid), nastyWood (weathered_peeling_timber: the blue paint over
# red wood is finer than BROAD and went grey), rustyMetal (rust_coarse_01: the blue patches went),
# marbleTile (floor_tiles_02: grey, not the original's banded sandstone).
SCAN_SIZE = 2048
BROAD = 0.1  # the original's tones are kept down to a tenth of its tile


def read_wad(path: Path) -> dict:
    data = path.read_bytes()
    _, count, offset = struct.unpack_from("<4sii", data, 0)
    out = {}
    for i in range(count):
        pos, _, _, kind, _, name = struct.unpack_from("<iiibbxx16s", data, offset + i * 32)
        if kind != 0x43:
            continue
        _, w, h = struct.unpack_from("<16sII", data, pos)
        mips = struct.unpack_from("<4I", data, pos + 24)
        pixels = data[pos + mips[0]:pos + mips[0] + w * h]
        palette_at = pos + mips[3] + (w // 8) * (h // 8)
        colours = struct.unpack_from("<H", data, palette_at)[0]
        image = Image.frombytes("P", (w, h), pixels)
        image.putpalette(data[palette_at + 2:palette_at + 2 + colours * 3])
        out[name.split(b"\0")[0].decode("latin1").lower()] = image.convert("RGB")
    return out


def upscale(esrgan: Path, image: Image.Image) -> Image.Image:
    w, h = image.size
    padded = Image.new("RGB", (w + 2 * PAD, h + 2 * PAD))
    for dx in (-1, 0, 1):
        for dy in (-1, 0, 1):
            padded.paste(image, (PAD + dx * w, PAD + dy * h))
    with tempfile.TemporaryDirectory() as tmp:
        src, dst = Path(tmp) / "in.png", Path(tmp) / "out.png"
        padded.save(src)
        subprocess.run([str(esrgan), "-i", str(src), "-o", str(dst), "-n", "realesrgan-x4plus",
                        "-s", str(SCALE)], check=True, cwd=esrgan.parent,
                       stdout=subprocess.DEVNULL, stderr=subprocess.DEVNULL)
        big = Image.open(dst).convert("RGB")
    s = SCALE * PAD
    return big.crop((s, s, s + SCALE * w, s + SCALE * h))


def keep_tone(original: Image.Image, big: Image.Image) -> Image.Image:
    """The original's colour at its own texel size, the upscale's detail below it."""
    size = original.size
    shrunk = big.resize(size, Image.Resampling.BOX)
    diff = np.asarray(original, np.float32) - np.asarray(shrunk, np.float32)
    # Back up in three channels as floats, wrapped so the tile's edges agree.
    lift = np.stack([
        np.asarray(Image.fromarray(np.tile(diff[..., c], (3, 3)), "F").resize(
            (big.width * 3, big.height * 3), Image.Resampling.BICUBIC), np.float32)
        for c in range(3)], -1)[big.height:2 * big.height, big.width:2 * big.width]
    return Image.fromarray(np.clip(np.asarray(big, np.float32) + lift, 0, 255).astype(np.uint8))


def wrap_blur(a: np.ndarray, sigma: float) -> np.ndarray:
    """Gaussian blur of a tile, wrapping at its edges (in frequency space, where a tile wraps)."""
    h, w = a.shape[:2]
    fy, fx = np.fft.fftfreq(h)[:, None], np.fft.fftfreq(w)[None, :]
    kernel = np.exp(-2 * (np.pi * sigma) ** 2 * (fx * fx + fy * fy))
    return np.stack([np.real(np.fft.ifft2(np.fft.fft2(a[..., c]) * kernel)) for c in range(a.shape[2])], -1)


def wrap_resize(a: np.ndarray, size: tuple) -> np.ndarray:
    h, w = a.shape[:2]
    out = []
    for c in range(a.shape[2]):
        tiled = Image.fromarray(np.tile(a[..., c].astype(np.float32), (3, 3)), "F").resize(
            (size[0] * 3, size[1] * 3), Image.Resampling.BICUBIC)
        out.append(np.asarray(tiled, np.float32)[size[1]:2 * size[1], size[0]:2 * size[0]])
    return np.stack(out, -1)


def from_scan(original: Image.Image, scan: Image.Image, across: int, down: int, turns: int) -> Image.Image:
    """The scan's detail over the original's broad colour.

    The scan gives the shading of every stone and plank finer than BROAD of the tile, at the
    original's own contrast, and half of its own tint; the original gives the colour of each
    area larger than that: the wall's hue, its stains, the dark band under a wall top."""
    scan = scan.convert("RGB").rotate(90 * turns, expand=True)
    tiled = Image.new("RGB", (scan.width * across, scan.height * down))
    for x in range(across):
        for y in range(down):
            tiled.paste(scan, (x * scan.width, y * scan.height))
    big = np.asarray(tiled.resize((SCAN_SIZE, SCAN_SIZE), Image.Resampling.LANCZOS), np.float32) / 255 + 1e-3
    orig = np.asarray(original, np.float32) / 255 + 1e-3
    lum = lambda a: (a * [0.2126, 0.7152, 0.0722]).sum(-1, keepdims=True)
    sigma = BROAD * SCAN_SIZE
    detail = np.log(lum(big)) - np.log(lum(wrap_blur(big, sigma)))
    orig_sigma = BROAD * original.width
    orig_detail = np.log(lum(orig)) - np.log(lum(wrap_blur(orig, orig_sigma)))
    contrast = np.clip(orig_detail.std() / (detail.std() + 1e-6), 0.6, 1.6)
    tint = (big / lum(big)) / (big / lum(big)).mean((0, 1))
    base = wrap_resize(wrap_blur(orig, orig_sigma), (SCAN_SIZE, SCAN_SIZE))
    out = base * np.exp(detail * contrast) * np.sqrt(tint)
    return Image.fromarray((np.clip(out, 0, 1) * 255 + 0.5).astype(np.uint8))


def write_web(name: str) -> None:
    """The browser's copy: half the stand-in's size, a quarter of its download and memory."""
    image = Image.open(OUT / f"{name}.webp").convert("RGB")
    image = image.resize((image.width // 2, image.height // 2), Image.Resampling.LANCZOS)
    image.save(WEB / f"{name}.webp", quality=90, method=6)


def main() -> None:
    parser = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawTextHelpFormatter)
    parser.add_argument("--scans", type=Path)
    parser.add_argument("--esrgan", type=Path)
    parser.add_argument("--web-only", action="store_true")
    parser.add_argument("names", nargs="*")
    args = parser.parse_args()
    if not args.web_only and not (args.scans and args.esrgan):
        parser.error("--scans and --esrgan are needed, unless --web-only")
    textures = read_wad(WAD)
    OUT.mkdir(parents=True, exist_ok=True)
    WEB.mkdir(parents=True, exist_ok=True)
    for name in args.names or TEXTURES:
        if not args.web_only:
            original = textures[name.lower()]
            if name in SCANS:
                scan, across, down, turns = SCANS[name]
                result = from_scan(original, Image.open(args.scans / f"{scan}_diff_2k.jpg"), across, down, turns)
            else:
                result = keep_tone(original, upscale(args.esrgan, original))
            result.save(OUT / f"{name}.webp", quality=90, method=6)
            print(name, original.size, "->", result.size)
        write_web(name)


if __name__ == "__main__":
    main()
