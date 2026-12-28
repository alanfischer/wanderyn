"""The island's ground for the GBA: Wanderyn's terrain mesh (a heightmap as a glTF grid) as a
grid of (colour, height) cells that the column renderer in src/ground.cpp marches over.

The mesh is the one the game draws (assets/models/maps/terrain.glb): 128 x 128 vertices in
metres, which the island's scene stretches 3.8 times up and lifts 2.8 m (scenes/levels/
island.tscn, its Terrain node). Its import turns it half a turn about y (scripts/import/
terrain_import.gd), so the game's heightmap stands square to the world, as this grid stands
square to the map. In map units that puts mesh x at map x, and mesh z at map -y.

On the way:
  heights   resampled every CELL units, bilinear; below the water's level, the water's.
  colour    the mesh's own colour map, at a sample a cell, lit once by the sun of the map's
            light_environment (its pitch and angle) by the slope; water a flat colour.
  margin    MARGIN cells of open water all round, so a ray from anywhere on the island reaches
            the far plane without leaving the grid: the renderer never tests its bounds.
"""

import base64
import io
import json
import math
import os
import struct
import subprocess
import tempfile

import numpy as np
from PIL import Image

CELL = 32.0           # map units between samples: twice a player's half width, so the floor
                      # grown for a player's footprint (tools/grow_ground.cpp) fits it exactly
GRID = 512            # cells a side, the island and its margin (a power of two: map::ground)
MARGIN = 128          # water cells before the island on each axis; at least as many after
ISLAND = GRID - 2 * MARGIN  # cells a side the island may have: the grid with no margin (finish)
UNITS_PER_METRE = 40  # the maps' scale: 0.025 m a unit
WATER_RGB = (38, 89, 115)  # island.tscn's water colour, as it looks from above


def read_glb(path):
    d = open(path, "rb").read()
    jl = struct.unpack_from("<I", d, 12)[0]
    j = json.loads(d[20:20 + jl])
    binoff = 20 + jl + 8

    def accessor(i, n):
        a = j["accessors"][i]
        bv = j["bufferViews"][a["bufferView"]]
        start = binoff + bv.get("byteOffset", 0) + a.get("byteOffset", 0)
        return np.frombuffer(d, np.float32, a["count"] * n, start).reshape(-1, n)

    prim = j["meshes"][0]["primitives"][0]
    pos = accessor(prim["attributes"]["POSITION"], 3)
    mat = j["materials"][prim["material"]] if "material" in prim else j["materials"][0]
    img = j["images"][j["textures"][mat["pbrMetallicRoughness"]["baseColorTexture"]["index"]]["source"]]
    if "uri" in img:
        data = base64.b64decode(img["uri"].split(",", 1)[1])
    else:
        bv = j["bufferViews"][img["bufferView"]]
        data = d[binoff + bv.get("byteOffset", 0):binoff + bv.get("byteOffset", 0) + bv["byteLength"]]
    colour = Image.open(io.BytesIO(data)).convert("RGB")
    return pos, colour


def sun_direction(ents):
    """Towards the sun, from the map's light_environment: its pitch (down is negative) and yaw."""
    e = next((e for e in ents if e.get("classname") == "light_environment"), {})
    yaw = float(e.get("angle", e.get("angles", "0 0 0").split()[1] if "angles" in e else 0))
    pitch = float(e.get("pitch", -60))
    p, y = math.radians(pitch), math.radians(yaw)
    d = np.array([math.cos(p) * math.cos(y), math.cos(p) * math.sin(y), math.sin(p)])
    return -d  # the light travels along d


def build(glb, ents, height_scale, lift, water_level):
    """(rgb n x n x 3 lit colours, heights n x n in map units (the water's surface over water),
    water mask, x0, y0, spacing, seabed (the heights under the water too)): sample (r, c) is at
    map (x0 + c * spacing, y0 + r * spacing), spacing CELL, n samples to cover the mesh."""
    pos, colour = read_glb(glb)
    xs = np.unique(pos[:, 0].round(4))
    zs = np.unique(pos[:, 2].round(4))
    n = len(xs)
    if len(zs) != n or len(pos) != n * n:
        raise SystemExit(f"{glb}: not a square grid")
    ix = np.searchsorted(xs, pos[:, 0].round(4))
    iz = np.searchsorted(zs, pos[:, 2].round(4))
    h = np.zeros((n, n))
    h[iz, ix] = pos[:, 1]
    # Map units, rows by map y ascending: mesh z descending.
    h = ((h * height_scale + lift) * UNITS_PER_METRE)[::-1]
    extent = (xs[-1] - xs[0]) * UNITS_PER_METRE
    size = int(math.floor(extent / CELL + 1e-6)) + 1
    if size + MARGIN * 2 > GRID:
        raise SystemExit(f"{glb}: {size} samples a side, too many for a {GRID} grid with its margin")
    # Sample c at c cells along, in the mesh's own spacing.
    t = np.arange(size) * CELL / (extent / (n - 1))
    i0 = np.minimum(np.floor(t).astype(int), n - 2)
    f = np.minimum(t - i0, 1.0)
    hr = h[i0] * (1 - f)[:, None] + h[i0 + 1] * f[:, None]
    heights = hr[:, i0] * (1 - f)[None, :] + hr[:, i0 + 1] * f[None, :]
    water_units = water_level * UNITS_PER_METRE
    water = heights < water_units
    seabed = heights.copy()
    heights = np.maximum(heights, water_units)

    spacing = CELL
    x0 = xs[0] * UNITS_PER_METRE
    y0 = -zs[-1] * UNITS_PER_METRE

    # The colour map's v runs along mesh z: its rows flip as the heights did.
    rgb = np.asarray(colour.resize((size, size), Image.BOX), np.float32)[::-1]
    gy, gx = np.gradient(heights, spacing)
    normal = np.dstack([-gx, -gy, np.ones_like(gx)])
    normal /= np.linalg.norm(normal, axis=2, keepdims=True)
    sun = sun_direction(ents)
    lambert = np.clip(normal @ sun, 0, 1)
    lit = rgb * (0.55 + 0.6 * lambert)[..., None]
    lit[water] = WATER_RGB
    return np.clip(lit, 0, 255).astype(np.uint8), heights, water, x0, y0, spacing, seabed


def pack(index, heights, x0, y0, spacing, sky_index, seabed, grow_tool=None):
    """The blob's ground section: map::ground, then GRID x GRID cells of colour | height << 8,
    row after row, by map y ascending, then GRID x GRID bytes of the floor: the heights with the
    seabed under the water, for walking and swimming (the cells hold the water's surface there).
    Then, with grow_tool (tools/grow_ground.cpp, built), the floor as the walk traces it: a grid
    for each hull's footprint, the floor grown by it (map::ground_hull)."""
    size = heights.shape[0]
    lo = float(heights.min())
    step = max(1, math.ceil((float(heights.max()) - lo) / 255))
    hb = np.clip(np.round((heights - lo) / step), 0, 255).astype(np.uint16)
    water = int(hb.min())
    sea_colour = int(index[heights <= lo + 0.5].flat[0]) if (heights <= lo + 0.5).any() else int(index[0, 0])
    cells = np.full((GRID, GRID), sea_colour | (water << 8), np.uint16)
    cells[MARGIN:MARGIN + size, MARGIN:MARGIN + size] = index.astype(np.uint16) | (hb << 8)
    # The grid's corner: cell (0, 0) spans half a spacing either side of its sample. In Godot's
    # axes, as the rest of the blob: its columns run along -x, its rows along +z.
    cx = x0 - (MARGIN + 0.5) * spacing
    cy = y0 - (MARGIN + 0.5) * spacing
    q16 = lambda v: int(round(v * 65536))
    floor_lo = float(seabed.min())
    floor_step = max(1, math.ceil((float(seabed.max()) - floor_lo) / 255))
    fb = np.clip(np.round((seabed - floor_lo) / floor_step), 0, 255).astype(np.uint8)
    floor = np.zeros((GRID, GRID), np.uint8)  # the margin: the deepest water
    floor[MARGIN:MARGIN + size, MARGIN:MARGIN + size] = fb
    head = struct.pack("<2iiiiiiiHBB", q16(-cx), q16(cy), q16(spacing), round((1 << 24) / spacing),
                       q16(lo), q16(step), q16(floor_lo), q16(floor_step), GRID, GRID.bit_length() - 1,
                       sky_index)
    section = head + cells.astype("<u2").tobytes() + floor.tobytes()
    if grow_tool:
        section += grow(grow_tool, section)
    return section


HEAD = "2iiiiiiiHBB"  # map::ground, up to its cells
HULL = "7i6HI"  # map::ground_hull
HULLS = 3  # map::ground_hull_count


def finish(section, trim=False, order="<"):
    """pack()'s section for another reader. trim: only the island's own cells, ISLAND a side
    with no margin, for the fx-CG50, whose renderer (src/ground.cpp's C lines) takes a sample
    off the grid for the sea, and whose add-in has no room for the margin. order: the byte order
    (">" for the fx-CG50). The walk's grids stay as they are, all of them, so the walk is the
    same: only where they sit in the section, and their byte order, change."""
    if not trim and order == "<":
        return section
    hs = struct.calcsize("<" + HEAD)
    head = list(struct.unpack_from("<" + HEAD, section))
    size = head[8]
    n = size * size
    cells = np.frombuffer(section, "<u2", n, hs).reshape(size, size)
    floor = np.frombuffer(section, np.uint8, n, hs + 2 * n).reshape(size, size)
    end = hs + 3 * n
    if trim:
        sea = cells[0, 0]
        keep = np.zeros((size, size), bool)
        keep[MARGIN:MARGIN + ISLAND, MARGIN:MARGIN + ISLAND] = True
        if (cells[~keep] != sea).any() or floor[~keep].any():
            raise SystemExit("ground: the margin is not all sea over the deepest water: it can't be trimmed")
        cells, floor = cells[keep].reshape(ISLAND, ISLAND), floor[keep].reshape(ISLAND, ISLAND)
        if (np.concatenate([cells[0], cells[-1], cells[:, 0], cells[:, -1]]) != sea).any():
            raise SystemExit("ground: the island's own rim is not all sea: off the grid can't be the sea")
        head[0] -= MARGIN * head[2]
        head[1] += MARGIN * head[2]
        head[8] = ISLAND
        head[9] = ISLAND.bit_length() - 1
    out = struct.pack(order + HEAD, *head) + cells.astype(order + "u2").tobytes() + floor.tobytes()
    if len(section) == end:
        return out
    at = end + (-end % 4)  # the grids' records, from a 4-byte boundary (map::ground::hulls)
    pad = bytes(-len(out) % 4)
    moved = len(out) + len(pad) - at
    records = b""
    for h in range(HULLS):
        r = list(struct.unpack_from("<" + HULL, section, at + h * struct.calcsize("<" + HULL)))
        r[-1] += moved
        records += struct.pack(order + HULL, *r)
    heights = np.frombuffer(section, "<u2", offset=at + HULLS * struct.calcsize("<" + HULL))
    return out + pad + records + heights.astype(order + "u2").tobytes()


def grow(tool, section):
    """The hulls' grids for a ground section, as tools/grow_ground.cpp bakes them: the same
    hop_heightfield_hull.h the game traces with grows them."""
    with tempfile.TemporaryDirectory() as d:
        src, out = os.path.join(d, "ground.bin"), os.path.join(d, "hulls.bin")
        with open(src, "wb") as f:
            f.write(section)
        subprocess.run([tool, src, out], check=True)
        with open(out, "rb") as f:
            return f.read()


def height_at(heights, x0, y0, spacing, x, y):
    """The ground's height under map (x, y), as the renderer draws it (the nearest sample)."""
    c = int(math.floor((x - x0) / spacing + 0.5))
    r = int(math.floor((y - y0) / spacing + 0.5))
    if 0 <= r < heights.shape[0] and 0 <= c < heights.shape[1]:
        return float(heights[r, c])
    return float(heights.min())
