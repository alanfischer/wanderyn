#!/usr/bin/env python3
"""Write a GoldSrc map's four collision hulls as the blob hop-godot's hop_bsp_hull.h walks in fixed16 (spike 0b).

    convert_hulls.py assets/maps/cathedral.bsp -o gba/build/cathedral_hulls.bin

Every number is little-endian (big-endian with --big-endian, for the fx-CG50) and rounded to
nearest. Distances are hop's fixed16 (Q16.16); normals are Q2.30, for the precision of the plane
distance n.p (see hop_bsp_hull.h).

    header   'HUL1', plane_count, node_count[4], root[4], planes_offset, nodes_offset[4]
    planes   plane_count x { int32 normal[3] (Q2.30), int32 dist (Q16.16), int32 type }
    nodes    per hull: node_count[h] x { int32 planenum, int16 children[2] }

Hull 0 is the BSP's node tree. Its children that are leaves become the leaf's contents (a leaf
out of range is solid, as hop-godot reads it), so it is stored the way clipnodes are and one
walk serves all four trees. Hulls 1 to 3 share the BSP's clipnodes, from their own roots.
"""
import argparse
import struct
import sys

LUMPS = ["entities", "planes", "textures", "vertexes", "visibility", "nodes", "texinfo", "faces",
         "lighting", "clipnodes", "leafs", "marksurfaces", "edges", "surfedges", "models"]
CONTENTS_SOLID = -2


def q16(x):
    return int(round(x * 65536.0))


def q30(x):
    return int(round(x * (1 << 30)))


def main():
    ap = argparse.ArgumentParser()
    ap.add_argument("bsp")
    ap.add_argument("-o", "--out", required=True)
    ap.add_argument("--big-endian", action="store_true",
                    help="write the blob big-endian, for the fx-CG50 (cg50/)")
    args = ap.parse_args()
    o = ">" if args.big_endian else "<"

    data = open(args.bsp, "rb").read()
    version, = struct.unpack_from("<i", data, 0)
    if version != 30:
        sys.exit(f"{args.bsp}: BSP version {version}, want 30")
    lump = {name: struct.unpack_from("<ii", data, 4 + 8 * i) for i, name in enumerate(LUMPS)}

    def rows(name, fmt):
        off, size = lump[name]
        n = size // struct.calcsize(fmt)
        return [struct.unpack_from(fmt, data, off + i * struct.calcsize(fmt)) for i in range(n)]

    planes = rows("planes", "<4fi")
    nodes = rows("nodes", "<i2h6h2H")
    clipnodes = rows("clipnodes", "<i2h")
    leafs = rows("leafs", "<ii6h2H4B")
    model = rows("models", "<9f4i3i")[0]
    heads = model[9:13]

    def leaf_child(c):
        if c >= 0:
            return c
        leaf = -1 - c
        return leafs[leaf][0] if 0 <= leaf < len(leafs) else CONTENTS_SOLID

    # In Godot's axes, as convert.py's turned(): x, y, z are the map's -x, z, y. A plane along the
    # map's x would then face along -x, but the trace reads a point's own x against an axial plane:
    # so it is turned to face +x, and its nodes' children swapped. A point on a plane is in front of
    # it; a raw step (1/65536) on the turned one's distance keeps such a point on the side it was.
    AXES = {0: 0, 1: 2, 2: 1, 3: 3, 4: 5, 5: 4}
    flipped = [p[4] == 0 for p in planes]
    planes = [((p[0], p[2], p[1]), 1 - q16(p[3]), AXES[p[4]]) if f else ((-p[0], p[2], p[1]), q16(p[3]), AXES[p[4]])
              for p, f in zip(planes, flipped)]

    def node(plane, front, back):
        return (plane, back, front) if flipped[plane] else (plane, front, back)

    trees = [[node(n[0], leaf_child(n[1]), leaf_child(n[2])) for n in nodes]]
    trees += [[node(*c) for c in clipnodes]] * 3
    counts = [len(t) for t in trees]

    head_fmt = o + "4s i 4i 4i i 4i"
    head_size = struct.calcsize(head_fmt)
    planes_offset = head_size
    plane_bytes = b"".join(struct.pack(o + "5i", *map(q30, n), dist, kind) for n, dist, kind in planes)
    # Hulls 1..3 are one array; their offsets are the same.
    tree0 = b"".join(struct.pack(o + "i2h", *n) for n in trees[0])
    tree1 = b"".join(struct.pack(o + "i2h", *n) for n in trees[1])
    nodes0_offset = planes_offset + len(plane_bytes)
    clip_offset = nodes0_offset + len(tree0)
    header = struct.pack(head_fmt, b"HUL2", len(planes), *counts, *heads, planes_offset,
                         nodes0_offset, clip_offset, clip_offset, clip_offset)
    blob = header + plane_bytes + tree0 + tree1
    open(args.out, "wb").write(blob)
    axial = sum(1 for p in planes if p[2] < 3)
    print(f"hulls: {len(planes)} planes ({axial} axial), {counts[0]} nodes, {counts[1]} clipnodes, "
          f"roots {list(heads)}, {len(blob)} bytes", file=sys.stderr)


if __name__ == "__main__":
    main()
