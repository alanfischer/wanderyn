#!/usr/bin/env python3
"""
Reshapes the island's heightmap: gentler hills, and dry land from the outpost to the cathedral.

    git show 17e2974:assets/terrain/terrainForMap.bmp > /tmp/original.bmp
    python3 tools/reshape_terrain.py /tmp/original.bmp

writes assets/terrain/terrainForMap.bmp and the terrain made of it (terrain_to_gltf.py), from the
heightmap as it was before (17e2974). Always start from that one: a second pass over the result
would flatten the hills again. Needs numpy and Pillow.

In order:
  bridge   ground raised across the channel, along the soldiers' way from the outpost to the
           cathedral (their story points in island.map), and wide enough for the fights on it.
  slopes   no slope steeper than MAX_SLOPE, on land or under the sea: each point goes midway
           between the lowest and the highest ground that limit allows over the whole island, so
           a cliff spreads both ways into a hillside. Then a little smoothing.
  KEPT     the level ground under the buildings, and the pit the cathedral's cellar stands in,
           stay exactly as they were: the maps' floors, walls and cellar are built to them.
           Ground that fell away under a wall's foot is raised to meet it. The slopes run down
           from their edges.

Places are metres as in island.map times 0.025: x along the map's x, z along its -y.
"""

import argparse
import math
from pathlib import Path

import numpy as np
from PIL import Image

from convert_all import TERRAIN_DETAIL, TERRAIN_HEIGHT_SCALE, TERRAIN_HEIGHTMAP, TERRAIN_SCALE, TERRAIN_TEXTURE
from terrain_to_gltf import create_terrain_gltf

ASSETS = Path(__file__).resolve().parent.parent / "assets"
# island.tscn's Terrain node: how it stretches and lifts the mesh.
STRETCH, LIFT = 3.8, 2.8
FLOOR = 0.2  # the buildings' ground
MAX_SLOPE = 32.0  # degrees
SMOOTH = 1.0  # sigma, in points

# The buildings, to a point or so past their walls: x0, z0, x1, z1.
KEPT = [
    (-73, -16, -44, 15),  # the outpost
    (-7, 63, 4, 74),  # Bob's shack
    (-4, 74, 7, 85),  # the ruin on the south shore
    (17, -79, 85, -38),  # the cathedral
    (17, -87, 33, -73),  # its cellar
]
PIT = (18, -85, 32, -74)  # in which ground DEEP below FLOOR is the cellar's hole, not a slope
DEEP = 1.0

# The bridge's crest, x, z and height, down its two sides (Fred's way and Jeff's), and how far
# past them it stays level.
BRIDGE = [
    [(-41.6, 14.0, 0.2), (-34.0, -4.0, -0.4), (-21.6, -29.2, -2.4)],
    [(-37.0, 19.0, 0.2), (-24.0, 0.0, -1.4), (-9.6, -19.2, -2.4)],
]
BRIDGE_MARGIN = 3.0


def inside(x, z, r):
    return (x >= r[0]) & (x <= r[2]) & (z >= r[1]) & (z <= r[3])


def bridge(x, z, slope):
    """The bridge's height at each point: ruled between its two sides, falling away at `slope`."""
    out = np.full(x.shape, -np.inf)
    a, b = (np.array(side) for side in BRIDGE)
    for t in np.linspace(0, 1, 81):
        for s in np.linspace(0, 1, 13):
            k = min(int(t * (len(a) - 1)), len(a) - 2)
            f = t * (len(a) - 1) - k
            p = (a[k] * (1 - f) + a[k + 1] * f) * (1 - s) + (b[k] * (1 - f) + b[k + 1] * f) * s
            d = np.maximum(np.hypot(x - p[0], z - p[1]) - BRIDGE_MARGIN, 0)
            out = np.maximum(out, p[2] - slope * d)
    return out


def cones(h, x, z, slope):
    """The highest and lowest surfaces no steeper than `slope` under and over the points h."""
    low, high = np.empty(x.size), np.empty(x.size)
    px, pz = x.ravel(), z.ravel()
    for i in range(0, x.size, 512):
        d = np.hypot(px[i:i + 512, None] - px[None], pz[i:i + 512, None] - pz[None]) * slope
        low[i:i + 512] = np.min(h.ravel() + d, axis=1)
        high[i:i + 512] = np.max(h.ravel() - d, axis=1)
    return low.reshape(x.shape), high.reshape(x.shape)


def smoothed(h, sigma):
    r = int(math.ceil(3 * sigma))
    k = np.exp(-0.5 * (np.arange(-r, r + 1) / sigma) ** 2)
    k /= k.sum()
    p = np.pad(h, r, mode="edge")
    p = np.apply_along_axis(lambda v: np.convolve(v, k, "valid"), 0, p)
    return np.apply_along_axis(lambda v: np.convolve(v, k, "valid"), 1, p)


def reshape(h, x, z):
    slope = math.tan(math.radians(MAX_SLOPE))
    built = np.zeros(h.shape, bool)
    for r in KEPT:
        built |= inside(x, z, r)
    # The kept ground is level but for the pit, which the slopes round it take no notice of.
    pit = inside(x, z, PIT) & (h < FLOOR - DEEP)
    level = np.where(pit | (built & (h < FLOOR)), FLOOR, h)
    kept = built & (level - FLOOR < 0.1)  # a hillside reaching in goes with its hill
    out = np.maximum(level, bridge(x, z, slope))
    out = np.where(kept, level, out)
    low, high = cones(out, x, z, slope)
    out = smoothed((low + high) / 2, SMOOTH)
    # Down from the kept ground's edges, or up to them, at the same slope.
    over, _ = cones(np.where(kept, level, np.inf), x, z, slope)
    _, under = cones(np.where(kept, level, -np.inf), x, z, slope)
    out = np.where(kept, level, np.clip(out, under, over))
    return np.where(pit, h, np.where(built, np.maximum(out, FLOOR), out))


def main():
    ap = argparse.ArgumentParser(description="Reshape the island's heightmap")
    ap.add_argument("original", help="terrainForMap.bmp as of 17e2974")
    ap.add_argument("--assets", type=Path, default=ASSETS, help="where to write (default: assets/)")
    args = ap.parse_args()

    grey = np.asarray(Image.open(args.original).convert("RGB"))[..., 0].astype(float)
    n = grey.shape[0]
    metres = TERRAIN_HEIGHT_SCALE * TERRAIN_SCALE * STRETCH  # from black to white
    at = (np.arange(n) - (n - 1) / 2) * TERRAIN_SCALE
    x, z = np.meshgrid(at, at)
    h = reshape((grey / 255 - 0.5) * metres + LIFT, x, z)
    grey = np.clip(np.round(((h - LIFT) / metres + 0.5) * 255), 0, 255).astype(np.uint8)

    heightmap = args.assets / "terrain" / TERRAIN_HEIGHTMAP
    heightmap.parent.mkdir(parents=True, exist_ok=True)
    Image.fromarray(np.dstack([grey] * 3)).save(heightmap)
    output = args.assets / "models" / "maps" / "terrain.glb"
    output.parent.mkdir(parents=True, exist_ok=True)
    create_terrain_gltf(heightmap_path=heightmap, output_path=output,
                        texture_path=ASSETS / "terrain" / TERRAIN_TEXTURE,
                        detail_path=ASSETS / "terrain" / TERRAIN_DETAIL,
                        scale=TERRAIN_SCALE, height_scale=TERRAIN_HEIGHT_SCALE)


if __name__ == "__main__":
    main()
