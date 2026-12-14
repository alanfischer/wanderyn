"""The island's ground for the GBA: Wanderyn's terrain mesh (a heightmap as a glTF grid) as a
grid of (colour, height) cells that the column renderer in src/ground.cpp marches over.

The mesh is the one the game draws (assets/models/maps/terrain.glb): 128 x 128 vertices in
metres, which the island's scene stretches 3.8 times up and lifts 2.8 m (scenes/levels/
island.tscn, its Terrain node, which also turns it half a turn about y). In map units that puts
mesh x at map x, and mesh z at map -y.

On the way:
  heights   resampled to SIZE samples a side, bilinear; below the water's level, the water's.
  colour    the mesh's own colour map, at SIZE a side, lit once by the sun of the map's
            light_environment (its pitch and angle) by the slope; water a flat colour.
  margin    MARGIN cells of open water all round, so a ray from anywhere on the island reaches
            the far plane without leaving the grid: the renderer never tests its bounds.
"""

import base64
import io
import json
import math
import struct

import numpy as np
from PIL import Image

SIZE = 256            # samples a side, over the mesh's extent
MARGIN = 128          # water cells each side
GRID = SIZE + 2 * MARGIN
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
    """(rgb SIZE x SIZE x 3 lit colours, heights SIZE x SIZE in map units (the water's surface
    over water), water mask, x0, y0, spacing, seabed (the heights under the water too)):
    sample (r, c) is at map (x0 + c * spacing, y0 + r * spacing)."""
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
    t = np.arange(SIZE) * (n - 1) / (SIZE - 1)
    i0 = np.minimum(np.floor(t).astype(int), n - 2)
    f = t - i0
    hr = h[i0] * (1 - f)[:, None] + h[i0 + 1] * f[:, None]
    heights = hr[:, i0] * (1 - f)[None, :] + hr[:, i0 + 1] * f[None, :]
    water_units = water_level * UNITS_PER_METRE
    water = heights < water_units
    seabed = heights.copy()
    heights = np.maximum(heights, water_units)

    extent = (xs[-1] - xs[0]) * UNITS_PER_METRE
    spacing = extent / (SIZE - 1)
    x0 = xs[0] * UNITS_PER_METRE
    y0 = -zs[-1] * UNITS_PER_METRE

    # The colour map's v runs along mesh z: its rows flip as the heights did.
    rgb = np.asarray(colour.resize((SIZE, SIZE), Image.BOX), np.float32)[::-1]
    gy, gx = np.gradient(heights, spacing)
    normal = np.dstack([-gx, -gy, np.ones_like(gx)])
    normal /= np.linalg.norm(normal, axis=2, keepdims=True)
    sun = sun_direction(ents)
    lambert = np.clip(normal @ sun, 0, 1)
    lit = rgb * (0.55 + 0.6 * lambert)[..., None]
    lit[water] = WATER_RGB
    return np.clip(lit, 0, 255).astype(np.uint8), heights, water, x0, y0, spacing, seabed


def pack(index, heights, x0, y0, spacing, sky_index, seabed):
    """The blob's ground section: map::ground, then GRID x GRID cells of colour | height << 8,
    row after row, by map y ascending, then GRID x GRID bytes of the floor: the heights with the
    seabed under the water, for walking and swimming (the cells hold the water's surface there)."""
    lo = float(heights.min())
    step = max(1, math.ceil((float(heights.max()) - lo) / 255))
    hb = np.clip(np.round((heights - lo) / step), 0, 255).astype(np.uint16)
    water = int(hb.min())
    sea_colour = int(index[heights <= lo + 0.5].flat[0]) if (heights <= lo + 0.5).any() else int(index[0, 0])
    cells = np.full((GRID, GRID), sea_colour | (water << 8), np.uint16)
    cells[MARGIN:MARGIN + SIZE, MARGIN:MARGIN + SIZE] = index.astype(np.uint16) | (hb << 8)
    # The grid's corner: cell (0, 0) spans half a spacing either side of its sample.
    cx = x0 - (MARGIN + 0.5) * spacing
    cy = y0 - (MARGIN + 0.5) * spacing
    q16 = lambda v: int(round(v * 65536))
    floor_lo = float(seabed.min())
    floor_step = max(1, math.ceil((float(seabed.max()) - floor_lo) / 255))
    fb = np.clip(np.round((seabed - floor_lo) / floor_step), 0, 255).astype(np.uint8)
    floor = np.zeros((GRID, GRID), np.uint8)  # the margin: the deepest water
    floor[MARGIN:MARGIN + SIZE, MARGIN:MARGIN + SIZE] = fb
    head = struct.pack("<2iiiiiiiHBB", q16(cx), q16(cy), q16(spacing), round((1 << 24) / spacing),
                       q16(lo), q16(step), q16(floor_lo), q16(floor_step), GRID, GRID.bit_length() - 1,
                       sky_index)
    return head + cells.astype("<u2").tobytes() + floor.tobytes()


def height_at(heights, x0, y0, spacing, x, y):
    """The ground's height under map (x, y), as the renderer draws it (the nearest sample)."""
    c = int(math.floor((x - x0) / spacing + 0.5))
    r = int(math.floor((y - y0) / spacing + 0.5))
    if 0 <= r < SIZE and 0 <= c < SIZE:
        return float(heights[r, c])
    return float(heights.min())
