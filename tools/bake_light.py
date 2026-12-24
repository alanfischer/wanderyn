#!/usr/bin/env python3
"""Adds a light to a compiled GoldSrc map, without its compiler: the entities, and the light itself
baked into the lightmaps of the faces it reaches.

    tools/bake_light.py assets/maps/island.bsp --at "-2704 336 77" --light "255 150 60 80" \\
        --range 6.5 --style 3 --entity "wanderyn_item_candle|-2704 336 64"

The light goes into a lightmap layer of its own, the --style's (GoldSrc's 3 is a candle's), beside
the layer the map was compiled with, which stays as it was. goldsrc-godot counts only the first as
the sky's, so night leaves this one alone. It is direct light with shadows, and no bounce.

The .map beside the .bsp gets the same entities, so that a compile from it has them too.
"""
import argparse
import math
import re
import struct
from pathlib import Path

import numpy as np

LUMPS = ("entities planes textures vertexes visibility nodes texinfo faces lighting clipnodes leafs "
         "marksurfaces edges surfedges models").split()
CONTENTS_SOLID = -2
GAMMA = 0.55  # a lightmap holds pow(light, GAMMA)
# How bright a light of intensity 80 is, times its colour, over the square of the distance; and how
# near (map units) it stops growing, or the wall by a candle would burn out white.
STRENGTH = 1400.0 / 80.0
SOFT = 40.0
# The flame's half width: its light is the mean from points this far about it, for soft shadows.
SIZE = 3.0
RADIUS = 700.0


class Bsp:
    def __init__(self, path):
        data = Path(path).read_bytes()
        assert struct.unpack_from("<i", data)[0] == 30, "not a GoldSrc BSP"
        where = [struct.unpack_from("<ii", data, 4 + 8 * i) for i in range(len(LUMPS))]
        self.lumps = {n: data[o:o + l] for n, (o, l) in zip(LUMPS, where)}
        self.order = [n for _, n in sorted((o, n) for n, (o, _) in zip(LUMPS, where))]
        rows = lambda n, f: list(struct.iter_unpack(f, self.lumps[n]))
        self.planes = rows("planes", "<4fi")
        self.verts = rows("vertexes", "<3f")
        self.nodes = rows("nodes", "<i2h6h2H")
        self.texinfo = rows("texinfo", "<8f2i")
        self.faces = rows("faces", "<HHiHH4Bi")
        self.edges = rows("edges", "<HH")
        self.surfedges = [r[0] for r in rows("surfedges", "<i")]
        self.contents = [r[0] for r in rows("leafs", "<ii6h2H4B")]
        self.root = rows("models", "<9f7i")[0][9]

    def polygon(self, face):
        out = []
        for e in self.surfedges[face[2]:face[2] + face[3]]:
            out.append(self.verts[self.edges[e][0] if e >= 0 else self.edges[-e][1]])
        return np.array(out)

    def normal(self, face):
        n = np.array(self.planes[face[0]][:3])
        return -n if face[1] else n

    def luxels(self, face):
        """Where the face's lightmap starts, in luxels, and its size: (s0, t0, w, h). In floats, as
        the compiler and the engine have it: a double keeps the texture axes' 1e-16s, which put an
        edge that is on a luxel just past it, and the lightmap a column out."""
        ti = np.array(self.texinfo[face[4]][:8], np.float32)
        out = []
        for ax in (ti[:4], ti[4:]):
            at = [np.float32(v[0] * ax[0] + v[1] * ax[1] + v[2] * ax[2] + ax[3])
                  for v in self.polygon(face).astype(np.float32)]
            out.append((math.floor(min(at) / 16), math.ceil(max(at) / 16)))
        (s0, s1), (t0, t1) = out
        return s0, t0, s1 - s0 + 1, t1 - t0 + 1

    def solid(self, p):
        node = self.root
        while node >= 0:
            pl, a, b = self.nodes[node][:3]
            nx, ny, nz, d, _ = self.planes[pl]
            node = a if nx * p[0] + ny * p[1] + nz * p[2] >= d else b
        return self.contents[-node - 1] == CONTENTS_SOLID

    def clear(self, a, b, node=None):
        """Whether nothing solid stands between a and b."""
        if node is None:
            node = self.root
        while node >= 0:
            pl, front, back = self.nodes[node][:3]
            nx, ny, nz, d, _ = self.planes[pl]
            da = nx * a[0] + ny * a[1] + nz * a[2] - d
            db = nx * b[0] + ny * b[1] + nz * b[2] - d
            if da >= 0 and db >= 0:
                node = front
            elif da < 0 and db < 0:
                node = back
            else:
                f = da / (da - db)
                mid = tuple(a[k] + (b[k] - a[k]) * f for k in range(3))
                near, far = (front, back) if da >= 0 else (back, front)
                return self.clear(a, mid, near) and self.clear(mid, b, far)
        return self.contents[-node - 1] != CONTENTS_SOLID

    def write(self, path):
        out = bytearray(4 + 8 * len(LUMPS))
        struct.pack_into("<i", out, 0, 30)
        for name in self.order:
            out += b"\0" * (-len(out) % 4)
            struct.pack_into("<ii", out, 4 + 8 * LUMPS.index(name), len(out), len(self.lumps[name]))
            out += self.lumps[name]
        Path(path).write_bytes(out)


def inside(poly, n, p):
    side = [np.dot(np.cross(b - a, p - a), n) for a, b in zip(poly, np.roll(poly, -1, axis=0))]
    return min(side) >= -1e-3 or max(side) <= 1e-3


def bake_face(bsp, face, sources, colour):
    """The face's new layer (h x w x 3 bytes), or None where the light does not reach it."""
    poly, n = bsp.polygon(face), bsp.normal(face)
    centre = poly.mean(axis=0)
    at = sources[0]
    if np.dot(at - poly[0], n) <= 0 or np.linalg.norm(np.clip(at, poly.min(0), poly.max(0)) - at) > RADIUS:
        return None
    ti = bsp.texinfo[face[4]]
    s, t = np.array(ti[0:3]), np.array(ti[4:7])
    s0, t0, w, h = bsp.luxels(face)
    to_world = np.linalg.inv(np.array([s, t, n]))
    light = np.full((h, w), np.nan)
    for y in range(h):
        for x in range(w):
            p = to_world @ np.array([(s0 + x) * 16 - ti[3], (t0 + y) * 16 - ti[7], np.dot(n, poly[0])])
            # A luxel past the face's edge is often in the next wall: it takes the light nearer in.
            for _ in range(5):
                if inside(poly, n, p):
                    break
                p = (p + centre) / 2
            p = p + n
            if bsp.solid(p):
                continue
            total = 0.0
            for q in sources:
                v = q - p
                d2 = float(v @ v)
                facing = float(v @ n) / math.sqrt(d2)
                if facing > 0 and bsp.clear(tuple(p), tuple(q)):
                    total += facing / (d2 + SOFT * SOFT)
            light[y, x] = total / len(sources)
    if np.isnan(light).all():
        return None
    while np.isnan(light).any():  # one in a wall takes its neighbours'
        pad = np.pad(light, 1, constant_values=np.nan)
        near = np.stack([pad[:-2, 1:-1], pad[2:, 1:-1], pad[1:-1, :-2], pad[1:-1, 2:]])
        have = ~np.isnan(near)
        fill = np.where(have, near, 0).sum(0) / np.maximum(have.sum(0), 1)
        light = np.where(np.isnan(light) & have.any(0), fill, light)
    rgb = np.clip(light[..., None] * colour, 0, 1) ** GAMMA * 255
    rgb = np.round(rgb).astype(np.uint8)
    return rgb if rgb.max() >= 4 else None


def entity(keys):
    return "{\n" + "".join(f'"{k}" "{v}"\n' for k, v in keys.items()) + "}\n"


def main():
    ap = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    ap.add_argument("bsp", type=Path)
    ap.add_argument("--at", required=True, metavar='"X Y Z"')
    ap.add_argument("--light", required=True, metavar='"R G B INTENSITY"')
    ap.add_argument("--range", type=float, help="metres the light reaches on what is not the map")
    ap.add_argument("--style", type=int, default=3)
    ap.add_argument("--entity", action="append", default=[], metavar='"CLASSNAME|X Y Z"')
    args = ap.parse_args()

    bsp = Bsp(args.bsp)
    ents = [{"classname": c, "angles": "0 0 0", "origin": o} for c, o in (e.split("|") for e in args.entity)]
    light = {"classname": "light", "origin": args.at, "_light": args.light, "_fade": "1.0", "style": args.style}
    if args.range:
        light["range"] = f"{args.range:g}"
    ents.append(light)
    text = bsp.lumps["entities"].rstrip(b"\0").decode("latin1")
    if any(f'"{args.at}"' in e and '"light"' in e for e in re.findall(r"\{.*?\}", text, re.S)):
        ap.error("the map has a light there already")

    at = np.array([float(c) for c in args.at.split()])
    r, g, b, power = (float(c) for c in args.light.split())
    # The colour is a screen's, the light linear.
    colour = (np.array([r, g, b]) / 255) ** 1.6 * STRENGTH * power
    offsets = [(0, 0, 0)] + [(SIZE * x, SIZE * y, SIZE * z) for x in (-1, 1) for y in (-1, 1) for z in (-1, 1)]
    sources = [at + o for o in offsets]
    assert not any(bsp.solid(q) for q in sources), "the light is inside a wall"

    lighting = bytearray(bsp.lumps["lighting"])
    faces = bytearray(bsp.lumps["faces"])
    lit = 0
    for i, face in enumerate(bsp.faces):
        styles, offset = list(face[5:9]), face[9]
        if styles[0] == 255 or offset < 0:
            continue
        layer = bake_face(bsp, face, sources, colour)
        if layer is None:
            continue
        size = layer.size
        used = styles.index(255) if 255 in styles else 4
        assert args.style not in styles and used < 4, f"face {i} has no room for style {args.style}"
        # Its layers lie end to end, so it moves to the end of the lighting, with one more.
        styles[used] = args.style
        moved = len(lighting)
        lighting += bytes(lighting[offset:offset + used * size]) + layer.tobytes()
        struct.pack_into("<4Bi", faces, i * 20 + 12, *styles, moved)
        lit += 1
    bsp.lumps["lighting"], bsp.lumps["faces"] = bytes(lighting), bytes(faces)
    bsp.lumps["entities"] = (text.rstrip("\n") + "\n" + "".join(map(entity, ents))).encode("latin1") + b"\0"
    bsp.write(args.bsp)
    source = args.bsp.with_suffix(".map")
    if source.exists():
        source.write_text(source.read_text().rstrip("\n") + "\n" + "".join(map(entity, ents)))
    print(f"{args.bsp}: {lit} faces lit, {len(lighting)} bytes of lighting")


if __name__ == "__main__":
    main()
