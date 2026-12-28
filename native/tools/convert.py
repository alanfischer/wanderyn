#!/usr/bin/env python3
"""Convert a GoldSrc map (BSP v30 + WAD3) into the blob the GBA renderer reads in place from ROM.

    convert.py assets/maps/cathedral.bsp assets/maps/textures.wad -o gba/build/cathedral.bin

More than one WAD may follow the map: a texture comes from the first that has it.

What goes in, and how it changes on the way:

  geometry   planes, nodes, leaves and vertices as the BSP has them (the tree is what the
             renderer walks). Faces on the same node with the same texture and facing are merged
             where they share an edge and stay convex: GoldSrc cuts them small for its lightmaps.
             Each face's surfedges become a plain vertex-index list. Positions become Q16.16 map
             units, normals Q30.
  textures   resampled from the full-size WAD image to at most 64 texels a side (box filter),
             mapped onto one global 256-colour palette shared by every texture, and tiled up
             to exactly 64 x 64 (the GBA's texel fetch assumes it).
  light      one level per face, 0..31: the average of its lightmap (style 0), area-weighted over
             merged faces. Faces whose texture name starts with '~' (stained glass) are full
             bright. Unlit faces get a dim floor.
  colormap   32 rows of 256 bytes: row l maps a palette colour to its nearest colour at light l.
  lightmaps  with --lightmaps (the fx-CG50's maps): each face's lightmap too, for light that varies
             across it. A merged face's is its parts' on one grid (they share a texinfo, so
             their luxels line up), gaps filled from their neighbours. A luxel is a byte, its
             light level (the curve below, not rounded) times 8; with --lightmaps 2, the mean of
             each 2 x 2 luxels, a quarter of the bytes. Per face: where its bytes start, its
             luxels across and down, and its grid in the face's own texel coordinates (u0, v0:
             where luxel 0 is; su, sv: luxels a texel, all Q16). No lightmap (w 0) on full
             bright faces and faces the BSP has none for: they keep their one level.
  fog        with --fog START END: fog in the sky's colour, from none at START map units ahead
             to all fog at END, where the renderer's far plane cuts the view. 16 more
             colormaps, each the 32 rows seen through more fog (in ROM: 128 KB), and the
             palette is fitted to fogged texels as well.
  visibility the PVS, decompressed to one bit row per leaf, so the GBA never runs the RLE.
  sky        faces textured "sky" are drawn in one flat colour, full bright: the average of the
             map's skybox (worldspawn's skyname, from --sky), or a grey-blue without one. Their
             texture becomes that colour, and they are flagged so the GBA always draws them with
             its cheap affine spans, which are exact on a flat texture.
  ground     with --ground: the island's terrain (tools/ground.py), drawn by its own column
             renderer into what the BSP leaves undrawn. Its colours join the palette; index 0
             is then kept for "undrawn" (nothing else maps to it), the sky's faces are dropped
             (the ground's pass paints the sky), and the cameras stand on its land.
  cameras    a fixed set of sample viewpoints for the benchmark: the player start, then
             eye-height spots: random ones on floors in empty leaves, or with --waypoints,
             the game's baked bot waypoints (places a player can reach: an open map's random
             floors are mostly mountain tops). Each has a random yaw. Seeded, so the same map
             always gives the same samples.
  story      the map's story points (its wanderyn_story entities): a name of up to 11
             characters (targetname), its number, and where it is, Q16 map units. The story
             (native/wanderyn/story.h) reads them, as the game's story_manager.gd does.
  things     the map's soldiers, darklings, golem, props and effects (wanderyn_monster_soldier,
             _darkling and _golem, wanderyn_item_*, wanderyn_weapon_* and wanderyn_effect entities): its
             kind (the classname's last word, capitalised: "Soldier", "Torch", "Effect") and its
             targetname (a darkling's: who it goes for first, "Player" by default), each up to 11
             characters, its body (skin, -1 a darkling's random one; an effect's type), its yaw
             (1024 to a turn) and its origin, Q16 map units.

The layout is described by `HEADER` below and mirrored by native/engine/map.h. Every array starts on a
4-byte boundary. Little-endian throughout, as the ARM7 is.
"""

import argparse
import math
import random
import struct
import sys

import numpy as np
from PIL import Image

import ground as ground_mod

LUMPS = ["entities", "planes", "textures", "vertexes", "visibility", "nodes", "texinfo",
         "faces", "lighting", "clipnodes", "leafs", "marksurfaces", "edges", "surfedges",
         "models"]
SPECS = {
    "planes": ("<3ffi", 20), "vertexes": ("<3f", 12), "edges": ("<2H", 4),
    "surfedges": ("<i", 4), "texinfo": ("<4f4fIi", 40), "faces": ("<HHiHH4Bi", 20),
    "nodes": ("<i8h2H", 24), "leafs": ("<ii6h2H4B", 28), "models": ("<9f7i", 64),
    "marksurfaces": ("<H", 2),
}
CONTENTS_EMPTY, CONTENTS_SOLID = -1, -2

MAX_TEX = 64          # texels a side on the GBA
LIGHT_LEVELS = 32
EYE_HEIGHT = 64       # map units above the floor (GoldSrc: 36 to the origin + 28 view offset)
NUM_CAMERAS = 64
ANGLES = 1024         # a full turn, in the GBA's angle units

MAGIC = 0x31424157    # 'WAB1'
# The blob's byte order: "<" for the GBA and the PC, ">" (--big-endian) for the fx-CG50's SH4, which
# runs add-ins big-endian. The renderer reads the blob in place, so it must be in the CPU's order.
OUT = "<"
VERSION = 8
FOG_LEVELS = 16       # colormap blocks from a little fog to all fog
FOG_BINS = 64         # steps of 1/z between the fog's far and near ends
FOG_BIN_BITS = 12     # the renderer's fog value is bin * 2^12


class Bsp:
    def __init__(self, path):
        self.raw = open(path, "rb").read()
        version = struct.unpack_from("<i", self.raw, 0)[0]
        if version != 30:
            sys.exit(f"{path}: BSP version {version}, want 30")
        self.dir = [struct.unpack_from("<ii", self.raw, 4 + i * 8) for i in range(len(LUMPS))]

    def blob(self, name):
        off, size = self.dir[LUMPS.index(name)]
        return self.raw[off:off + size]

    def rows(self, name):
        fmt, size = SPECS[name]
        data = self.blob(name)
        rows = [struct.unpack_from(fmt, data, i) for i in range(0, len(data), size)]
        return [r[0] for r in rows] if len(rows) and len(rows[0]) == 1 else rows

    def entities(self):
        text = self.blob("entities").decode("latin1")
        ents, cur = [], None
        for line in text.splitlines():
            line = line.strip()
            if line == "{":
                cur = {}
            elif line == "}":
                ents.append(cur)
            elif line.startswith('"') and cur is not None:
                parts = line.split('"')
                cur[parts[1]] = parts[3]
        return ents


def read_wad(path):
    """name (lower case) -> (w, h, RGB uint8 array h x w x 3) for every miptex in a WAD3."""
    d = open(path, "rb").read()
    magic, count, diroff = struct.unpack_from("<4sii", d, 0)
    if magic != b"WAD3":
        sys.exit(f"{path}: not a WAD3")
    out = {}
    for i in range(count):
        pos, _, _, typ, comp, _, name = struct.unpack_from("<iiibbh16s", d, diroff + i * 32)
        if typ != 0x43 or comp:
            continue
        out[name.split(b"\0")[0].decode().lower()] = parse_miptex(d, pos)
    return out


def parse_miptex(d, pos):
    _, w, h, o0, _, _, o3 = struct.unpack_from("<16sII4I", d, pos)
    idx = np.frombuffer(d, np.uint8, w * h, pos + o0).reshape(h, w)
    pal_at = pos + o3 + (w // 8) * (h // 8)
    ncol = struct.unpack_from("<H", d, pal_at)[0]
    pal = np.frombuffer(d, np.uint8, ncol * 3, pal_at + 2).reshape(ncol, 3)
    return w, h, pal[idx]


def downsample(rgb, w, h):
    # A side that isn't a power of two (Wizard Wars has 48, 80, 96 and 160) goes to the nearest
    # one first: the GBA wraps texels with a mask. The face's texture axes scale with it.
    pw, ph = (1 << max(0, round(math.log2(n))) for n in (w, h))
    k = max(1, max(pw, ph) // MAX_TEX)   # one factor for both axes keeps the texel square
    tw, th = max(1, pw // k), max(1, ph // k)
    img = Image.fromarray(rgb, "RGB")
    if (tw, th) != (w, h):
        img = img.resize((tw, th), Image.BOX)
    return tw, th, np.asarray(img, np.uint8)


# Light curve: lightmap average (0..255) to level 0..31. GoldSrc maps are lit dim and drawn
# with a gamma lift, so the curve lifts the low end and saturates a little above mid grey.
def light_level(avg):
    x = min(1.0, avg / 160.0)
    return max(4, min(LIGHT_LEVELS - 1, round((LIGHT_LEVELS - 1) * x ** 0.55)))


def luxel_levels(rgb):
    """Light levels of luxels (... x 3 RGB) as light_level() has them, unrounded, times 8: a byte each."""
    x = np.minimum(1.0, rgb.astype(np.float32).mean(axis=-1) / 160.0)
    level = np.clip((LIGHT_LEVELS - 1) * x ** 0.55, 4, LIGHT_LEVELS - 1)
    return np.round(level * 8).astype(np.uint8)


def face_lightmap(members, rects, lighting, step):
    """A merged face's lightmap: its parts' luxels on one grid (they share a texinfo), the gaps
    filled from their neighbours. (smin, tmin): the grid's luxel 0 in luxels; then the bytes,
    h x w. With step 2, the mean of each 2 x 2 luxels."""
    parts = [rects[fi] for fi in members]
    s0, t0 = min(r[0] for r in parts), min(r[1] for r in parts)
    w = max(r[0] + r[2] for r in parts) - s0
    h = max(r[1] + r[3] for r in parts) - t0
    grid = np.zeros((h, w), np.float32)
    have = np.zeros((h, w), bool)
    for (rs, rt, rw, rh, lofs) in parts:
        rgb = np.frombuffer(lighting, np.uint8, rw * rh * 3, lofs).reshape(rh, rw, 3)
        grid[rt - t0:rt - t0 + rh, rs - s0:rs - s0 + rw] = luxel_levels(rgb)
        have[rt - t0:rt - t0 + rh, rs - s0:rs - s0 + rw] = True
    while not have.all():  # each gap takes the mean of its filled neighbours, a ring at a time
        total = np.zeros_like(grid)
        count = np.zeros_like(grid)
        for dy, dx in ((-1, 0), (1, 0), (0, -1), (0, 1)):
            src = np.roll(np.roll(np.where(have, grid, 0), dy, 0), dx, 1)
            ok = np.roll(np.roll(have, dy, 0), dx, 1)
            if dy == -1: ok[-1, :] = False
            if dy == 1: ok[0, :] = False
            if dx == -1: ok[:, -1] = False
            if dx == 1: ok[:, 0] = False
            total += np.where(ok, src, 0)
            count += ok
        fill = ~have & (count > 0)
        grid[fill] = total[fill] / count[fill]
        have |= fill
    if step == 2:
        ph, pw = h % 2, w % 2
        g = np.pad(grid, ((0, ph), (0, pw)), mode="edge")
        grid = g.reshape(g.shape[0] // 2, 2, g.shape[1] // 2, 2).mean(axis=(1, 3))
    return s0, t0, np.round(grid).astype(np.uint8)


def light_scale(level):
    """Brightness multiplier of a colormap row. Level 31 is the texture as painted."""
    return level / (LIGHT_LEVELS - 1)


def sky_colour(folder, ents):
    """The skybox's average colour: its four sides' upper halves and its top. A grey-blue if
    there is no skybox to read."""
    name = next((e.get("skyname") for e in ents if e.get("classname") == "worldspawn"), None)
    if folder and name:
        try:
            parts = []
            for side in ("ft", "bk", "lf", "rt", "up"):
                rgb = np.asarray(Image.open(f"{folder}/{name}{side}.tga").convert("RGB"), np.float32)
                parts.append((rgb if side == "up" else rgb[: rgb.shape[0] // 2]).reshape(-1, 3))
            return tuple(int(round(c)) for c in np.concatenate(parts).mean(axis=0))
        except OSError:
            print(f"warning: no skybox {name} in {folder}", file=sys.stderr)
    return (96, 104, 120)


def build_palette(images, fog_rgb=None):
    """One 256-colour palette for every texture, at every light level the colormap uses.
    Index 0 is black and 255 is white (kept for the HUD); 254 colours are fitted to the art,
    sampled bright and dark so that the shaded rows of the colormap have colours to land on,
    and, with fog, part way to the fog colour, for the fog's colormaps."""
    tiles = []
    for rgb in images:
        f = rgb.astype(np.float32)
        for s in (1.0, 0.7, 0.45, 0.25):
            tiles.append((f * s).reshape(-1, 3))
        if fog_rgb is not None:
            for s in (1.0, 0.45):
                for t in (0.35, 0.7):
                    tiles.append((f * s * (1 - t) + np.float32(fog_rgb) * t).reshape(-1, 3))
    sample = np.concatenate(tiles).clip(0, 255).astype(np.uint8)
    side = int(math.ceil(math.sqrt(len(sample))))
    pad = np.zeros((side * side - len(sample), 3), np.uint8)
    img = Image.fromarray(np.concatenate([sample, pad]).reshape(side, side, 3), "RGB")
    q = img.quantize(colors=254, method=Image.Quantize.MEDIANCUT, dither=Image.Dither.NONE)
    fitted = np.array(q.getpalette()[:254 * 3], np.uint8).reshape(-1, 3)
    if len(fitted) < 254:
        fitted = np.concatenate([fitted, np.zeros((254 - len(fitted), 3), np.uint8)])
    return np.concatenate([[[0, 0, 0]], fitted, [[255, 255, 255]]]).astype(np.uint8)


def nearest(palette, rgb):
    """Index of the nearest palette colour for each row of rgb (N x 3), weighted for the eye."""
    w = np.array([0.30, 0.59, 0.11], np.float32) ** 0.5
    p = palette.astype(np.float32) * w
    c = rgb.astype(np.float32).reshape(-1, 3) * w
    out = np.empty(len(c), np.int32)
    for i in range(0, len(c), 4096):
        d = ((c[i:i + 4096, None, :] - p[None, :, :]) ** 2).sum(-1)
        out[i:i + 4096] = d.argmin(1)
    return out


def to_palette(palette, rgb, reserve0=False):
    h, w, _ = rgb.shape
    pimg = Image.new("P", (1, 1))
    pimg.putpalette(palette.reshape(-1).tolist())
    q = Image.fromarray(rgb, "RGB").quantize(palette=pimg, dither=Image.Dither.FLOYDSTEINBERG)
    idx = np.asarray(q, np.uint8).reshape(h, w).copy()
    if reserve0:  # PIL's dither can still land on index 0: the nearest of the rest instead
        zero = idx == 0
        if zero.any():
            idx[zero] = 1 + nearest(palette[1:], rgb[zero])
    return idx


def colormap(palette):
    rows = []
    for level in range(LIGHT_LEVELS):
        rows.append(nearest(palette, palette.astype(np.float32) * light_scale(level)))
    return np.array(rows, np.uint8)


def fog_maps(palette, fog_rgb):
    """FOG_LEVELS blocks of LIGHT_LEVELS colormap rows: block f - 1 is the colormap seen through
    fog f / FOG_LEVELS of the way to fog_rgb. The last is all fog."""
    lit = [palette.astype(np.float32) * light_scale(level) for level in range(LIGHT_LEVELS)]
    blocks = []
    for f in range(1, FOG_LEVELS + 1):
        t = f / FOG_LEVELS
        blocks += [nearest(palette, c * (1 - t) + np.float32(fog_rgb) * t) for c in lit]
    return np.array(blocks, np.uint8)


def fog_params(start, end, index):
    """The renderer's fog numbers. It works in steps of 1/z, which is linear across a face on
    screen: bin b (fog value b * 2^FOG_BIN_BITS) is 1/z = 1/end + b / g, so bin 0 is the far end
    and bin FOG_BINS the near one. Its fog level is the level at the far edge of the bin.
      g: fog value = g / z - c, with g = scale * 2^FOG_BIN_BITS and z in map units
      c: g / end
      k: g / 7680, for a face's linear fog value (see render.cpp's setup_face)"""
    scale = FOG_BINS / (1 / start - 1 / end)
    g = scale * (1 << FOG_BIN_BITS)
    levels = []
    for b in range(FOG_BINS + 1):
        z = 1 / (1 / end + b / scale)
        levels.append(max(0, min(FOG_LEVELS, round(FOG_LEVELS * (z - start) / (end - start)))))
    head = struct.pack(OUT + "5iBBBB", q16(start), q16(end), round(g), round(g / end), round(g / 7680),
                       index, FOG_LEVELS, FOG_BINS, FOG_BIN_BITS)
    body = bytes(levels)
    return head + body + bytes(-len(body) % 4)


def bgr555(palette):
    p = palette.astype(np.int32) >> 3
    return (p[:, 0] | (p[:, 1] << 5) | (p[:, 2] << 10)).astype(np.uint16)


MAX_FACE_VERTS = 11  # the GBA renderer's limit: its max_poly, 17, less one for each of six clip planes


def polygon_area(pts):
    """Area of a planar polygon in 3D."""
    cx = cy = cz = 0.0
    for i in range(len(pts)):
        a, b = pts[i], pts[(i + 1) % len(pts)]
        cx += a[1] * b[2] - a[2] * b[1]
        cy += a[2] * b[0] - a[0] * b[2]
        cz += a[0] * b[1] - a[1] * b[0]
    return 0.5 * math.sqrt(cx * cx + cy * cy + cz * cz)


def merge_polygons(pa, pb, verts, normal):
    """The union of two polygons (vertex index lists, same winding) sharing an edge, if it is
    convex; else None. normal points the way the winding turns."""
    def key(v):
        return tuple(round(c, 3) for c in verts[v])
    ka, kb = [key(v) for v in pa], [key(v) for v in pb]
    for i in range(len(pa)):
        a0, a1 = ka[i], ka[(i + 1) % len(pa)]
        for j in range(len(pb)):
            if kb[j] == a1 and kb[(j + 1) % len(pb)] == a0:
                merged = pa[:i + 1] + [pb[(j + 2 + k) % len(pb)] for k in range(len(pb) - 2)] + pa[i + 1:]
                # Polygons sharing more than one edge splice into spikes (x, y, x): fold them.
                changed = True
                while changed and len(merged) >= 3:
                    changed = False
                    m = len(merged)
                    for k in range(m):
                        if key(merged[(k - 1) % m]) == key(merged[(k + 1) % m]):
                            drop = {k, (k + 1) % m}
                            merged = [v for t, v in enumerate(merged) if t not in drop]
                            changed = True
                            break
                keys = [key(v) for v in merged]
                if len(merged) < 3 or len(set(keys)) != len(keys):
                    return None
                if is_convex([verts[v] for v in merged], normal):
                    return merged
    return None


def drop_collinear(vlist, verts, eps=1 / 64):
    """vlist without the vertices lying on the line through their neighbours (within eps map
    units): the BSP's T-junction points. The polygon is the same; each is a vertex less to
    transform and an edge less to walk."""
    out = list(vlist)
    changed = True
    while changed and len(out) > 3:
        changed = False
        for k in range(len(out)):
            a, p, c = (verts[out[(k + d) % len(out)]] for d in (-1, 0, 1))
            ac = [c[i] - a[i] for i in range(3)]
            ap = [p[i] - a[i] for i in range(3)]
            cr = (ac[1] * ap[2] - ac[2] * ap[1], ac[2] * ap[0] - ac[0] * ap[2],
                  ac[0] * ap[1] - ac[1] * ap[0])
            lac = math.sqrt(sum(x * x for x in ac))
            if lac > 0 and math.sqrt(sum(x * x for x in cr)) / lac < eps:
                del out[k]
                changed = True
                break
    return out


def is_convex(pts, normal):
    m = len(pts)
    for i in range(m):
        a, b, c = pts[i], pts[(i + 1) % m], pts[(i + 2) % m]
        e1 = [b[k] - a[k] for k in range(3)]
        e2 = [c[k] - b[k] for k in range(3)]
        cr = (e1[1] * e2[2] - e1[2] * e2[1], e1[2] * e2[0] - e1[0] * e2[2],
              e1[0] * e2[1] - e1[1] * e2[0])
        if sum(cr[k] * normal[k] for k in range(3)) < -1e-3:
            return False
    return True


def q16(x):
    return int(round(x * 65536))


def decompress_vis(vis, offset, numleafs):
    """One row of the PVS: a bit per leaf 1..numleafs (bit i = leaf i+1)."""
    row = bytearray((numleafs + 7) // 8)
    if offset < 0:
        return bytes(b"\xff" * len(row))
    i, o = 0, offset
    while i < len(row):
        b = vis[o]
        o += 1
        if b:
            row[i] = b
            i += 1
        else:
            i += vis[o]
            o += 1
    return bytes(row)


def point_leaf(nodes, planes, p):
    n = 0
    while n >= 0:
        node = nodes[n]
        nx, ny, nz, dist, _ = planes[node[0]]
        side = 0 if nx * p[0] + ny * p[1] + nz * p[2] - dist >= 0 else 1
        n = node[1 + side]
    return -1 - n


def turned(v):
    """A place, or a way, in the map's axes (x, y, z up), in Godot's, which the native builds use:
    x, y up, z, still in map units."""
    x, y, z = v
    return -x, z, y


def turned_box(b):
    """The same for a box: its mins, then its maxs."""
    return -b[3], b[2], b[1], -b[0], b[5], b[4]


def turned_yaw(a):
    """A yaw (ANGLES to a turn) from the map's, 0 along its +x, to Godot's, 0 along -z."""
    return (a + ANGLES // 4) % ANGLES


def read_waypoints(path):
    """Floor positions from a Wizard Wars baked waypoint file (maps/waypoints/<map>.gen_wpt),
    in map units. The file has them in Godot's space: metres, y up."""
    d = open(path, "rb").read()
    if d[:8] != b"WWGENWPT":
        sys.exit(f"{path}: not a baked waypoint file")
    n = struct.unpack_from("<I", d, 12)[0]
    out = []
    for i in range(n):
        x, y, z, _ = struct.unpack_from("<3fI", d, 16 + 16 * i)
        out.append((-x / 0.025, z / 0.025, y / 0.025))
    return out


def sample_cameras(bsp, nodes, planes, leafs, ents, rng, waypoints=None):
    """Benchmark viewpoints: the player start, then spots at eye height above a floor."""
    def contents(p):
        return leafs[point_leaf(nodes, planes, p)][0]

    # The start: the first team spawn, where Wizard Wars (as TFC) puts its players; a map's
    # info_player_start may be anywhere. Else the info_player_start.
    cams = []
    for cls in ("info_player_teamspawn", "info_player_start"):
        e = next((e for e in ents if e.get("classname") == cls), None)
        if e:
            x, y, z = map(float, e["origin"].split())
            yaw = float(e.get("angles", "0 0 0").split()[1])
            cams.append((x, y, z + 28, int(yaw / 360 * ANGLES) % ANGLES, 0))
            break
    if waypoints:
        for x, y, z in rng.sample(waypoints, len(waypoints)):
            if len(cams) == NUM_CAMERAS:
                break
            if contents((x, y, z + EYE_HEIGHT)) == CONTENTS_EMPTY:
                cams.append((x, y, z + EYE_HEIGHT, rng.randrange(ANGLES), 0))
        return cams
    mins = bsp.rows("models")[0][0:3]
    maxs = bsp.rows("models")[0][3:6]
    tries = 0
    while len(cams) < NUM_CAMERAS and tries < 200000:
        tries += 1
        p = [rng.uniform(mins[i] + 16, maxs[i] - 16) for i in range(3)]
        if contents(p) != CONTENTS_EMPTY:
            continue
        # Drop to the floor, then stand up.
        z = p[2]
        while z > mins[2] and contents((p[0], p[1], z - 4)) == CONTENTS_EMPTY:
            z -= 4
        if z <= mins[2] + 1:
            continue
        eye = (p[0], p[1], z + EYE_HEIGHT)
        # Room to stand: empty up to the eye and a little above, and a body's width around it.
        if any(contents((eye[0] + dx, eye[1] + dy, eye[2] + dz)) != CONTENTS_EMPTY
               for dx, dy, dz in ((0, 0, 0), (0, 0, 8), (16, 0, -32), (-16, 0, -32),
                                  (0, 16, -32), (0, -16, -32))):
            continue
        cams.append((eye[0], eye[1], eye[2], rng.randrange(ANGLES), 0))
    return cams


def ground_spots(ground, rng, count=2000):
    """Floor positions on the ground's land, as waypoints are: (x, y, z) in map units."""
    lit, heights, water, x0, y0, spacing, _ = ground
    land = np.argwhere(~water)
    spots = []
    while len(spots) < count:
        r, c = land[rng.randrange(len(land))]
        if water[max(0, r - 2):r + 3, max(0, c - 2):c + 3].any():
            continue  # not on the shore: the eye would be over the water
        x, y = x0 + c * spacing, y0 + r * spacing
        spots.append((x, y, ground_mod.height_at(heights, x0, y0, spacing, x, y)))
    return spots


def main():
    ap = argparse.ArgumentParser(description=__doc__.split("\n\n")[0])
    ap.add_argument("bsp")
    ap.add_argument("wad", nargs="+")
    ap.add_argument("-o", "--out", required=True)
    ap.add_argument("--palette-png", help="also write the palette and textures as a PNG sheet")
    ap.add_argument("--sky", help="the folder of skybox images, <skyname><side>.tga")
    ap.add_argument("--waypoints", help="the game's baked waypoints, to place the cameras")
    ap.add_argument("--fog", nargs=2, type=float, metavar=("START", "END"),
                    help="fog from START map units ahead to all fog at END, the far plane")
    ap.add_argument("--sky-rgb", nargs=3, type=int, metavar=("R", "G", "B"),
                    help="the sky's colour, where the map has no skybox to average")
    ap.add_argument("--ground", metavar="GLB", help="the terrain mesh, as tools/ground.py reads it")
    ap.add_argument("--ground-scale", type=float, default=3.8, help="the scene's stretch of its heights")
    ap.add_argument("--ground-lift", type=float, default=2.8, help="the scene's lift of it, metres")
    ap.add_argument("--water", type=float, default=-5.0, help="the water's level, metres")
    ap.add_argument("--lightmaps", nargs="?", type=int, const=1, choices=(1, 2), metavar="STEP",
                    help="also write each face's lightmap, every STEP luxels (1 or 2)")
    ap.add_argument("--big-endian", action="store_true",
                    help="write the blob big-endian, for the fx-CG50 (cg50/)")
    ap.add_argument("--ground-trim", action="store_true",
                    help="the island's own cells only, no margin of water: for the fx-CG50 (cg50/), whose "
                         "renderer draws the sea off the grid and whose add-in has no room for the margin")
    ap.add_argument("--grow-ground", metavar="TOOL",
                    help="tools/grow_ground.cpp, built: bakes the floor each hull walks on")
    args = ap.parse_args()
    global OUT
    if args.big_endian:
        OUT = ">"

    bsp = Bsp(args.bsp)
    planes = bsp.rows("planes")
    verts = bsp.rows("vertexes")
    edges = bsp.rows("edges")
    surfedges = bsp.rows("surfedges")
    texinfo = bsp.rows("texinfo")
    faces = bsp.rows("faces")
    nodes = bsp.rows("nodes")
    leafs = bsp.rows("leafs")
    marks = bsp.rows("marksurfaces")
    lighting = bsp.blob("lighting")
    vis = bsp.blob("visibility")
    ents = bsp.entities()

    # --- textures -------------------------------------------------------------------------
    tdata = bsp.blob("textures")
    ntex = struct.unpack_from("<i", tdata, 0)[0]
    toffs = struct.unpack_from(f"<{ntex}i", tdata, 4)
    wad = {}
    for path in reversed(args.wad):  # the first WAD named wins
        wad.update(read_wad(path))
    tex_names, tex_src = [], []
    for off in toffs:
        if off < 0:  # an empty slot: no face uses it
            tex_names.append("")
            tex_src.append((16, 16, np.full((16, 16, 3), 128, np.uint8)))
            continue
        name, w, h, o0, *_ = struct.unpack_from("<16sII4I", tdata, off)
        name = name.split(b"\0")[0].decode()
        if o0:
            src = parse_miptex(tdata, off)
        elif name.lower() in wad:
            src = wad[name.lower()]
        else:
            print(f"warning: texture {name} not found; using grey", file=sys.stderr)
            src = (w, h, np.full((h, w, 3), 128, np.uint8))
        tex_names.append(name)
        tex_src.append(src)
    small = [downsample(rgb, w, h) for (w, h, rgb) in tex_src]
    has_sky = any(n.lower() == "sky" for n in tex_names) or bool(args.ground)
    sky_rgb = (tuple(args.sky_rgb) if args.sky_rgb else sky_colour(args.sky, ents)) if has_sky else None
    extra = [np.full((8, 8, 3), sky_rgb, np.uint8)] if has_sky else []
    ground = None
    if args.ground:
        ground = ground_mod.build(args.ground, ents, args.ground_scale, args.ground_lift, args.water)
        extra.append(ground[0])
    # Fog is the sky's colour, so that the sky's faces and what lies past the far plane match.
    fog_rgb = None
    if args.fog:
        fog_rgb = sky_rgb if has_sky else (96, 104, 120)
        if not 0 < args.fog[0] < args.fog[1] <= 4096:
            sys.exit("--fog wants 0 < START < END <= 4096")
        extra.append(np.full((8, 8, 3), fog_rgb, np.uint8))
    palette = build_palette([rgb for (_, _, rgb) in small] + extra, fog_rgb)
    if ground:
        # Index 0 means "undrawn" to the ground's pass: nothing may map to it. It stays black in
        # the palette (the status bar is index 0), and black's nearest other colour stands in.
        palette[0] = (255, 0, 255)
    sky_index = int(nearest(palette, np.array([sky_rgb], np.uint8))[0]) if has_sky else 0
    cmap = colormap(palette)
    fog = None
    if args.fog:
        fog_index = int(nearest(palette, np.array([fog_rgb], np.uint8))[0])
        fog = (fog_params(args.fog[0], args.fog[1], fog_index), fog_maps(palette, fog_rgb))
    # Every texture is stored 64 x 64, so the GBA's texel fetch uses constant shifts and masks.
    # A smaller one is tiled up: it repeats anyway, so drawing is unchanged.
    tex_idx = []
    for name, (tw, th, rgb) in zip(tex_names, small):
        if name.lower() == "sky":
            tex_idx.append(np.full((MAX_TEX, MAX_TEX), sky_index, np.uint8))
            continue
        idx = to_palette(palette, rgb, bool(ground))
        tex_idx.append(np.tile(idx, (MAX_TEX // th, MAX_TEX // tw)))

    # --- faces ------------------------------------------------------------------------------
    # Per BSP face: its polygon (vertex indices), and its light as (lightmap average, or None
    # for full bright) with its area as the weight when faces merge.
    polys, lights, areas, rects = [], [], [], []  # rects: (smin, tmin, w, h, offset) in luxels
    for fi, (pl, side, fe, ne, ti, s0, s1, s2, s3, lofs) in enumerate(faces):
        vlist = []
        for k in range(ne):
            se = surfedges[fe + k]
            vlist.append(edges[se][0] if se >= 0 else edges[-se][1])
        sx, sy, sz, so, tx, ty, tz, to, miptex, flags = texinfo[ti]
        rect = None
        if tex_names[miptex].startswith("~") or tex_names[miptex].lower() == "sky":
            light = None
        elif s0 == 255 or lofs < 0:
            light = 0.0
        else:
            us = [sum(a * b for a, b in zip(verts[v], (sx, sy, sz))) + so for v in vlist]
            vs = [sum(a * b for a, b in zip(verts[v], (tx, ty, tz))) + to for v in vlist]
            lw = math.ceil(max(us) / 16) - math.floor(min(us) / 16) + 1
            lh = math.ceil(max(vs) / 16) - math.floor(min(vs) / 16) + 1
            light = float(np.frombuffer(lighting, np.uint8, lw * lh * 3, lofs).mean())
            rect = (math.floor(min(us) / 16), math.floor(min(vs) / 16), lw, lh, lofs)
        polys.append(vlist)
        lights.append(light)
        rects.append(rect)
        areas.append(polygon_area([verts[v] for v in vlist]))

    # Merge: on each node, faces with the same texinfo and facing that share an edge, while the
    # union stays convex. GoldSrc cuts faces at most 256 texels across for its lightmaps; whole
    # walls are fewer faces to transform and set up, and fewer span breaks.
    new_faces = []            # (plane, side, texinfo, vertex list, light, area)
    face_map = [-1] * len(faces)  # -1: dropped
    node_faces = []
    merged_away = 0
    for ni, nd in enumerate(nodes):
        first = len(new_faces)
        groups = {}
        for fi in range(nd[9], nd[9] + nd[10]):
            if ground and tex_names[texinfo[faces[fi][4]][8]].lower() == "sky":
                continue  # the ground's pass paints the sky
            groups.setdefault((faces[fi][4], faces[fi][1]), []).append(fi)
        for (ti, side), fis in groups.items():
            items = [[list(polys[fi]), [fi]] for fi in fis]
            pn = planes[nd[0]][:3]
            # GoldSrc winds faces clockwise seen from the front: test convexity against -normal.
            normal = [c if side else -c for c in pn]
            changed = True
            while changed:
                changed = False
                for i in range(len(items)):
                    for j in range(i + 1, len(items)):
                        m = merge_polygons(items[i][0], items[j][0], verts, normal)
                        if m is not None and len(drop_collinear(m, verts)) <= MAX_FACE_VERTS:
                            items[i] = [m, items[i][1] + items[j][1]]
                            del items[j]
                            merged_away += 1
                            changed = True
                            break
                    if changed:
                        break
            for poly, members in items:
                for fi in members:
                    face_map[fi] = len(new_faces)
                lit = [fi for fi in members if lights[fi] is not None]
                if len(lit) < len(members):
                    light = None
                else:
                    w = sum(areas[fi] for fi in members) or 1.0
                    light = sum(lights[fi] * areas[fi] for fi in members) / w
                new_faces.append((nd[0], side, ti, poly, light, members))
        node_faces.append((first, len(new_faces) - first))

    face_rows, facevert_rows = [], []
    refs = sum(len(f[3]) for f in new_faces)
    new_faces = [(pl, side, ti, drop_collinear(vlist, verts), light, members)
                 for pl, side, ti, vlist, light, members in new_faces]
    left = sum(len(f[3]) for f in new_faces)
    worst = max(len(f[3]) for f in new_faces)
    if worst > MAX_FACE_VERTS:
        sys.exit(f"a face has {worst} vertices; the renderer takes {MAX_FACE_VERTS}")
    print(f"face vertices: {refs}, {left} without collinear ones", file=sys.stderr)
    for pl, side, ti, vlist, light, _ in new_faces:
        sx, sy, sz, so, tx, ty, tz, to, miptex, flags = texinfo[ti]
        w0, h0, _ = tex_src[miptex]
        tw, th, _ = small[miptex]
        ks, kt = tw / w0, th / h0
        level = LIGHT_LEVELS - 1 if light is None else light_level(light)
        flags = 1 if tex_names[miptex].lower() == "sky" else 0  # bit 0: sky, always affine
        face_rows.append((pl, side, level, len(facevert_rows), len(vlist), miptex, flags,
                          [round(c * ks * (1 << 24)) for c in turned((sx, sy, sz))], q16(so * ks),
                          [round(c * kt * (1 << 24)) for c in turned((tx, ty, tz))], q16(to * kt)))
        facevert_rows.extend(vlist)
    # Lightmaps (--lightmaps): see the docstring. In the face's own texel coordinates, as soff
    # and toff have them (the texture as stored, ks of the WAD's size), luxel 0 is at texel
    # 16 smin ks (at the middle of the first 2 x 2 with step 2), and a texel is 1 / (16 ks)
    # luxels (half that with step 2).
    light_rows, light_bytes = [], b""
    if args.lightmaps:
        step = args.lightmaps
        for pl, side, ti, vlist, light, members in new_faces:
            if light is None or any(rects[fi] is None for fi in members):
                light_rows.append((0, 0, 0, 0, 0, 0, 0))
                continue
            miptex = texinfo[ti][8]
            w0, h0, _ = tex_src[miptex]
            tw, th, _ = small[miptex]
            ks, kt = tw / w0, th / h0
            s0, t0, grid = face_lightmap(members, rects, lighting, step)
            mid = (step - 1) / 2  # the middle of a 2 x 2, in luxels
            light_rows.append((len(light_bytes), grid.shape[1], grid.shape[0],
                               q16(16 * (s0 + mid) * ks), q16(16 * (t0 + mid) * kt),
                               q16(1 / (16 * ks * step)), q16(1 / (16 * kt * step))))
            light_bytes += grid.tobytes()
        print(f"lightmaps: {len(light_bytes)} bytes for {sum(1 for r in light_rows if r[1])} faces",
              file=sys.stderr)

    # Leaves list the merged faces, once each.
    new_marks, leaf_marks = [], []
    for l in leafs:
        seen = []
        for m in marks[l[8]:l[8] + l[9]]:
            if face_map[m] >= 0 and face_map[m] not in seen:
                seen.append(face_map[m])
        leaf_marks.append((len(new_marks), len(seen)))
        new_marks += seen
    marks = new_marks
    print(f"faces: {len(faces)} in the BSP, {len(new_faces)} after merging", file=sys.stderr)

    # --- tree -------------------------------------------------------------------------------
    node_parent = [-1] * len(nodes)
    leaf_parent = [-1] * len(leafs)
    for i, n in enumerate(nodes):
        for c in n[1:3]:
            if c >= 0:
                node_parent[c] = i
            else:
                leaf_parent[-1 - c] = i
    numleafs = len(leafs) - 1          # leaf 0 is the shared solid leaf
    visrow = ((numleafs + 7) // 8 + 3) & ~3
    # The PVS has rows for the world's leaves only (the brush entities' leaves come after them,
    # and the renderer never reaches them), and its rows are only as long as the world's leaves.
    visleafs = bsp.rows("models")[0][13]
    vis_rows = bytearray()
    for i in range(1, len(leafs)):
        row = decompress_vis(vis, leafs[i][1], visleafs) if i <= visleafs else b""
        vis_rows += row + bytes(visrow - len(row))

    rng = random.Random(1)
    waypoints = read_waypoints(args.waypoints) if args.waypoints else None
    if ground and not waypoints:
        waypoints = ground_spots(ground, rng)
    cams = sample_cameras(bsp, nodes, planes, leafs, ents, rng, waypoints)

    # --- pack ---------------------------------------------------------------------------------
    sections = {}
    sections["planes"] = b"".join(
        struct.pack(OUT + "4i", *(round(c * (1 << 30)) for c in turned((nx, ny, nz))), q16(d))
        for nx, ny, nz, d, _ in planes)
    sections["nodes"] = b"".join(
        struct.pack(OUT + "H2h6h3H", n[0], n[1], n[2], *turned_box(n[3:9]), *node_faces[i], node_parent[i] & 0xFFFF)
        for i, n in enumerate(nodes))
    sections["leaves"] = b"".join(
        struct.pack(OUT + "hh6hHHi", l[0], leaf_parent[i], *turned_box(l[2:8]), *leaf_marks[i],
                    (i - 1) * visrow if i else -1)
        for i, l in enumerate(leafs))
    sections["marks"] = struct.pack(OUT + f"{len(marks)}H", *marks)
    sections["faces"] = b"".join(
        struct.pack(OUT + "HBBHHHH4i4i", f[0], f[1], f[2], f[3], f[4], f[5], f[6], *f[7], f[8],
                    *f[9], f[10])
        for f in face_rows)
    sections["faceverts"] = struct.pack(OUT + f"{len(facevert_rows)}H", *facevert_rows)
    if max(abs(c) for v in verts for c in v) > 4096:
        sys.exit("a vertex is beyond 4,096 units: the renderer's transform takes no more")
    sections["verts"] = b"".join(struct.pack(OUT + "3i", *(q16(c) for c in turned(v))) for v in verts)
    texheads, texbytes = b"", b""
    for idx in tex_idx:
        th, tw = idx.shape
        texheads += struct.pack(OUT + "HHBBHI", tw, th, tw.bit_length() - 1, th.bit_length() - 1,
                                0, len(texbytes))
        texbytes += idx.tobytes()
        texbytes += bytes(-len(texbytes) % 4)
    sections["textures"] = texheads
    sections["texdata"] = texbytes
    sections["vis"] = bytes(vis_rows)
    out_palette = palette.copy()
    out_palette[0] = (0, 0, 0)  # with ground, kept for "undrawn" but black on screen
    sections["palette"] = bgr555(out_palette).astype(OUT + "u2").tobytes()
    sections["colormap"] = cmap.tobytes()
    sections["cameras"] = b"".join(
        struct.pack(OUT + "3ihh", *(q16(c) for c in turned((x, y, z))), turned_yaw(yaw), pitch) for x, y, z, yaw, pitch in cams)
    story = [e for e in ents if e.get("classname") == "wanderyn_story"]
    sections["story"] = b"".join(
        struct.pack(OUT + "12shh3i", e.get("targetname", "").encode("latin1")[:11],
                    int(e.get("number", "0")), 0, *(q16(c) for c in turned(map(float, e["origin"].split()))))
        for e in story)
    things = [e for e in ents if e.get("classname") in ("wanderyn_monster_soldier", "wanderyn_monster_darkling",
                                                          "wanderyn_monster_golem", "wanderyn_effect")
              or e.get("classname", "").startswith(("wanderyn_item_", "wanderyn_weapon_"))]

    def thing_name_body(e):
        """A darkling's name is who it goes for first, and its body -1 when it has none (a random
        skin), as darkling.gd's setup() reads them; the rest's, their targetname and body (or an
        effect's type)."""
        if e["classname"] == "wanderyn_monster_darkling":
            return e.get("target", "Player"), int(e.get("body", "-1"))
        return e.get("targetname", ""), int(e.get("body", e.get("type", "0")))

    sections["things"] = b"".join(
        struct.pack(OUT + "12s12shh3i", e["classname"].rsplit("_", 1)[1].capitalize().encode("latin1")[:11],
                    name.encode("latin1")[:11], body,
                    turned_yaw(round(float(e.get("angles", "0 0 0").split()[1]) / 360 * ANGLES)),
                    *(q16(c) for c in turned(map(float, e["origin"].split()))))
        for e in things for name, body in [thing_name_body(e)])
    sections["fog"] = fog[0] if fog else b""
    sections["fogmaps"] = fog[1].tobytes() if fog else b""
    sections["lights"] = (b"".join(struct.pack(OUT + "IHH4i", off, w, h, u0, v0, su, sv)
                                   for off, w, h, u0, v0, su, sv in light_rows) + light_bytes)
    if ground:
        if not args.grow_ground:
            sys.exit("--ground needs --grow-ground: the walk traces the floor its hulls grow")
        lit, heights, _, x0, y0, spacing, seabed = ground
        if args.fog and not args.ground_trim and args.fog[1] * math.sqrt(2) > ground_mod.MARGIN * spacing:
            sys.exit("--fog END is past the ground's margin of water: a ray could leave its grid")
        gidx = to_palette(palette, lit, True)
        section = ground_mod.pack(gidx, heights, x0, y0, spacing, sky_index, seabed, args.grow_ground)
        sections["ground"] = ground_mod.finish(section, args.ground_trim, OUT)
    else:
        sections["ground"] = b""

    counts = {"planes": len(planes), "nodes": len(nodes), "leaves": len(leafs),
              "marks": len(marks), "faces": len(face_rows), "faceverts": len(facevert_rows),
              "verts": len(verts), "textures": len(small), "texdata": len(texbytes),
              "vis": visrow, "palette": 256, "colormap": LIGHT_LEVELS, "cameras": len(cams),
              "fog": 1 if fog else 0, "fogmaps": FOG_LEVELS if fog else 0,
              "ground": 1 if ground else 0, "story": len(story),
              "things": len(things), "lights": len(light_rows)}
    order = list(counts)
    header_size = 8 + 8 * len(order)
    body, offsets = b"", {}
    for name in order:
        body += bytes(-(header_size + len(body)) % 4)
        offsets[name] = header_size + len(body)
        body += sections[name]
    header = struct.pack(OUT + "II", MAGIC, VERSION)
    for name in order:
        header += struct.pack(OUT + "II", offsets[name], counts[name])
    out = header + body
    with open(args.out, "wb") as f:
        f.write(out)

    print(f"{args.out}: {len(out)} bytes; {len(face_rows)} faces, {len(verts)} verts, "
          f"{len(nodes)} nodes, {len(leafs)} leaves, {len(small)} textures "
          f"({len(texbytes)} bytes), {len(cams)} cameras")
    if args.palette_png:
        sheet_w = (MAX_TEX + 1) * len(small)
        sheet = np.zeros((MAX_TEX + 20, max(sheet_w, 256), 3), np.uint8)
        x = 0
        for idx in tex_idx:
            th, tw = idx.shape
            sheet[:th, x:x + tw] = palette[idx]
            x += tw + 1
        for i in range(256):
            sheet[MAX_TEX + 4:MAX_TEX + 20, i] = palette[i]
        Image.fromarray(sheet).resize((sheet.shape[1] * 3, sheet.shape[0] * 3),
                                      Image.NEAREST).save(args.palette_png)


if __name__ == "__main__":
    main()
