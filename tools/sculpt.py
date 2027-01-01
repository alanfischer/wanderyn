"""Models sculpted in code: solids of blended shapes, cut down to a few triangles, with what was cut away baked into
their pictures. tools/model_art.py makes the game's with it.

A Solid is a distance field: capsules, ellipsoids and blocks melted into and carved out of each other, each riding a
bone. mesh() turns one into a fine mesh; lighten() has Blender (its quadric decimation, and its UV packing) bring the
pieces of a model down to their triangles; Bake then finds, for each texel, the place on the solid it stands for, and
with it the texel's normal, how shut in it is and its colour. write_glb() puts the result in a .glb in place of the
mesh that is there: its nodes, skin and animations stay as they are.

Needs numpy, scipy, Pillow and Blender (BLENDER, or the macOS app).
"""
import json
import os
import struct
import subprocess
import tempfile
from concurrent.futures import ThreadPoolExecutor

import numpy as np
from scipy.ndimage import distance_transform_edt, map_coordinates

BLENDER = os.environ.get("BLENDER", "/Applications/Blender.app/Contents/MacOS/Blender")


def unit(v):
    v = np.asarray(v, float)
    return v / np.maximum(np.linalg.norm(v, axis=-1, keepdims=True), 1e-9)


def soft(a, lo, hi):
    t = np.clip((a - lo) / (hi - lo), 0, 1)
    return t * t * (3 - 2 * t)


def mix(a, b, t):
    """From colours a to colours b, by t for each place."""
    a, b, t = np.asarray(a, float), np.asarray(b, float), np.asarray(t, float)
    return a + (b - a) * (t[..., None] if t.ndim else t)


def smin(a, b, k):
    if k <= 0:
        return np.minimum(a, b)
    h = np.maximum(k - np.abs(a - b), 0) / k
    return np.minimum(a, b) - h * h * k * 0.25


class Noise:
    """Smooth noise in space, about -1 to 1."""

    def __init__(self, seed):
        self.grid = np.random.default_rng(seed).uniform(-1, 1, (32, 32, 32)).astype(np.float32)

    def at(self, p, size):
        q = np.asarray(p) / size
        f = q - np.floor(q)
        q = np.floor(q) + f * f * (3 - 2 * f)
        return map_coordinates(self.grid, np.moveaxis(q % 32, -1, 0), order=1, mode="grid-wrap")

    def fbm(self, p, size, octaves=4):
        out, amp, total = 0.0, 1.0, 0.0
        for o in range(octaves):
            out = out + amp * self.at(np.asarray(p) + 7.3 * o, size / 2 ** o)
            total += amp
            amp *= 0.5
        return out / total

    def crack(self, p, size, warp=0.35):
        """How far a place is from the nearest of a net of lines, 0 on one."""
        p = np.asarray(p) + size * warp * np.stack([self.at(np.asarray(p) + s, size * 0.6) for s in (3, 41, 77)], -1)
        cell = np.floor(p / size)
        near = np.full(p.shape[:-1] + (2,), 9.0)
        for o in np.ndindex(3, 3, 3):
            c = cell + np.array(o) - 1
            i = (c % 32).astype(int)
            jitter = np.stack([self.grid[(i[..., 0] + s) % 32, i[..., 1], (i[..., 2] + s) % 32] for s in (0, 11, 23)], -1)
            d = np.linalg.norm(p / size - c - 0.5 - 0.45 * jitter, axis=-1)
            near = np.where((d < near[..., 0])[..., None], np.stack([d, near[..., 0]], -1),
                            np.where((d < near[..., 1])[..., None], np.stack([near[..., 0], d], -1), near))
        return (near[..., 1] - near[..., 0]) * size


_POOL = ThreadPoolExecutor(max(1, (os.cpu_count() or 2) - 2))


def _spread(fn, p, lot=6000):
    """fn(p), a lot of neighbours at a time, on every core but two."""
    if len(p) <= lot:
        return fn(p)
    c = np.floor(p / 6).astype(int)
    order = np.lexsort((np.floor(p[:, 1] / 2), c[:, 0], c[:, 1], c[:, 2]))
    lots = np.array_split(order, len(p) // lot + 1)
    out = np.empty(len(p))
    for at, d in zip(lots, _POOL.map(lambda i: fn(p[i]), lots)):
        out[at] = d
    return out


class Solid:
    """Shapes added to and cut from each other in order. mirror: x < 0 is x > 0 over again."""

    def __init__(self, mirror=False):
        self.mirror, self.shapes = mirror, []
        self.detail = None  # detail(p, solid) -> how far the surface stands out there, for the pictures alone

    def _put(self, fn, k, bone, stuff, cut):
        self.shapes.append((fn, k, bone, stuff, cut))
        return self

    def limb(self, points, radii, k=1.0, bone=None, stuff="skin", cut=False):
        """A tapering tube through points."""
        for (a, b), (ra, rb) in zip(zip(points, points[1:]), zip(radii, radii[1:])):
            a, b = np.array(a, float), np.array(b, float)
            ab = b - a
            L = max(ab @ ab, 1e-9)

            def fn(p, a=a, ab=ab, L=L, ra=ra, rb=rb):
                t = np.clip((p - a) @ ab / L, 0, 1)
                return np.linalg.norm(p - a - t[..., None] * ab, axis=-1) - (ra + (rb - ra) * t)
            self._put(fn, k, bone, stuff, cut)
        return self

    def ball(self, at, size, k=1.0, bone=None, stuff="skin", cut=False, axes=None):
        """An ellipsoid. axes: rows, its own x, y and z ways."""
        at, r = np.array(at, float), np.broadcast_to(np.array(size, float), 3)
        R = np.eye(3) if axes is None else np.array(axes, float)

        def fn(p):
            q = (p - at) @ R.T
            a = np.linalg.norm(q / r, axis=-1)
            return a * (a - 1) / np.maximum(np.linalg.norm(q / (r * r), axis=-1), 1e-6)
        return self._put(fn, k, bone, stuff, cut)

    def block(self, at, half, round=0.5, k=1.0, bone=None, stuff="stone", cut=False, axes=None, taper=0.0, chips=None):
        """A block with rounded edges. taper: how much narrower (x, y) its +z end is. chips: planes that cut it,
        (way, how far from its middle)."""
        at, h = np.array(at, float), np.array(half, float)
        R = np.eye(3) if axes is None else np.array(axes, float)
        tx, ty = (taper, taper) if np.isscalar(taper) else taper

        def fn(p):
            q = (p - at) @ R.T
            s = q[..., 2] / h[2] * 0.5 + 0.5
            grow = np.stack([1 - tx * np.clip(s, 0, 1), 1 - ty * np.clip(s, 0, 1), np.ones_like(s)], -1)
            e = np.abs(q) - h * grow + round
            d = np.linalg.norm(np.maximum(e, 0), axis=-1) + np.minimum(e.max(-1), 0) - round
            for way, far in chips or ():
                d = -smin(-d, -(q @ unit(way) - far), round)
            return d
        return self._put(fn, k, bone, stuff, cut)

    def plate(self, over, thick, region, k=0.0, bone=None, stuff="steel", round=0.25):
        """What lies `thick` over another solid, where region(p) is less than 0."""
        def fn(p):
            return -smin(-(over._far(p.reshape(-1, 3)).reshape(p.shape[:-1]) - thick), -region(p), round)
        return self._put(fn, k, bone, stuff, False)

    def without(self, stuff):
        """The solid less what is cut in it of a stuff: for a light mesh, which the finest cuts would only tear."""
        out = Solid(self.mirror)
        out.shapes = [s for s in self.shapes if not (s[4] and s[3] == stuff)]
        return out

    def _in(self, p):
        p = np.asarray(p, float)
        return np.concatenate([np.abs(p[..., :1]), p[..., 1:]], -1) if self.mirror else p

    def far(self, p):
        """How far places are from the surface, less than 0 inside."""
        p = self._in(p)
        return _spread(self._far, p.reshape(-1, 3)).reshape(p.shape[:-1])

    def _far(self, p):
        # shapes that no place here can feel are left out
        mid = (p.min(0) + p.max(0)) / 2
        reach = np.linalg.norm(p - mid, axis=1).max()
        at = [float(fn(mid[None])[0]) for fn, _, _, _, _ in self.shapes]
        low = min(a for a, s in zip(at, self.shapes) if not s[4]) + reach
        d = np.full(len(p), 1e3)
        for a, (fn, k, _, _, cut) in zip(at, self.shapes):
            if a - 1.6 * reach > (2.0 if cut else low) + k + 1:
                continue
            d = -smin(-d, fn(p), k) if cut else smin(d, fn(p), k)
        return d

    def fine(self, p):
        d = self.far(p)
        return d - _spread(lambda q: self.detail(q, self), self._in(p)) if self.detail else d

    def slope(self, p, far=None, e=0.05):
        far = far or self.far
        return unit(np.stack([far(p + e * a) - far(p - e * a) for a in np.eye(3)], -1))

    def stuffs(self, p, blur=0.12):
        """What a place is made of: {stuff: 0..1}."""
        p = self._in(p)
        # as in _far, shapes too far off to matter are left out: worth it where the places are close together
        mid = (p.min(0) + p.max(0)) / 2
        reach = np.linalg.norm(p - mid, axis=1).max()
        at = [abs(float(fn(mid[None])[0])) if cut else float(fn(mid[None])[0]) for fn, _, _, _, cut in self.shapes]
        low = min(a for a, s in zip(at, self.shapes) if not s[4]) + 1.6 * reach
        near = {}
        for a, (fn, _, _, stuff, cut) in zip(at, self.shapes):
            if a - 1.6 * reach > low + 12 * blur:
                continue
            d = fn(p)
            if cut:
                if stuff is not None:
                    d = np.abs(d)
                else:
                    continue
            near[stuff] = np.minimum(near.get(stuff, 1e3), d)
        low = np.min(list(near.values()), axis=0)
        w = {s: np.exp(-(d - low) / blur) for s, d in near.items()}
        total = sum(w.values())
        return {s: a / total for s, a in w.items()}

    def weights(self, p, bones, blur=1.0):
        """Each place's bones, by how near their shapes are: (four indices, four weights)."""
        q = self._in(p)
        W = np.zeros((len(q), bones))
        shapes = [(fn(q), bone) for fn, _, bone, _, cut in self.shapes if not cut and bone is not None]
        low = np.min([d for d, _ in shapes], axis=0)
        left = np.asarray(p)[:, 0] < 0
        for d, bone in shapes:
            w = np.exp(-(d - low) / blur)
            here, there = bone if isinstance(bone, tuple) else (bone, bone)
            W[~left, here] = np.maximum(W[~left, here], w[~left])
            W[left, there] = np.maximum(W[left, there], w[left])
        W[W < 0.04] = 0
        J = np.argsort(-W, axis=1)[:, :4]
        w = np.take_along_axis(W, J, 1)
        J = np.where(w > 0, J, 0)
        return J, w / w.sum(1, keepdims=True)

    def mesh(self, lo, hi, step):
        """The surface in a box, as quads: a vertex in each cell it crosses."""
        axes = [np.arange(a, b + step, step) for a, b in zip(lo, hi)]
        n = [len(a) for a in axes]
        # coarsely first, then finely only by the surface
        few = 5
        coarse = [a[::few] for a in axes]
        C = self.far(np.stack(np.meshgrid(*coarse, indexing="ij"), -1))
        near = np.abs(C) < step * few * 1.8
        D = np.repeat(np.repeat(np.repeat(C, few, 0), few, 1), few, 2)[:n[0], :n[1], :n[2]].astype(np.float32)
        near = np.repeat(np.repeat(np.repeat(near, few, 0), few, 1), few, 2)[:n[0], :n[1], :n[2]]
        at = np.argwhere(near)
        D[near] = self.far(np.stack([a[i] for a, i in zip(axes, at.T)], -1))
        inside = D < 0
        c = [s - 1 for s in n]
        total, count = np.zeros(c + [3]), np.zeros(c)
        for ax in range(3):
            o = [a for a in range(3) if a != ax]
            for s in np.ndindex(2, 2):
                at = [slice(0, c[0]), slice(0, c[1]), slice(0, c[2])]
                for a, k in zip(o, s):
                    at[a] = slice(k, k + c[a])
                to = list(at)
                to[ax] = slice(1, c[ax] + 1)
                a, b = D[tuple(at)], D[tuple(to)]
                on = (a < 0) != (b < 0)
                t = np.where(on, a / np.where(on, a - b, 1), 0)
                total[..., ax] += t * on
                for q, k in zip(o, s):
                    total[..., q] += k * on
                count += on
        has = count > 0
        index = np.full(c, -1)
        index[has] = np.arange(has.sum())
        V = (np.argwhere(has) + total[has] / count[has][:, None]) * step + np.array([a[0] for a in axes])
        Q = []
        for ax in range(3):
            u, v = (ax + 1) % 3, (ax + 2) % 3
            at = [slice(1, c[a]) for a in range(3)]
            at[ax] = slice(0, c[ax])
            to = list(at)
            to[ax] = slice(1, c[ax] + 1)
            a, b = inside[tuple(at)], inside[tuple(to)]
            for on, turn in ((a & ~b, 1), (b & ~a, -1)):
                g = np.argwhere(on) + np.array([0 if k == ax else 1 for k in range(3)])
                E = np.eye(3, dtype=int)
                ring = [g - E[u] - E[v], g - E[v], g, g - E[u]]
                Q.append(np.stack([index[tuple(r.T)] for r in ring[::turn]], -1))
        Q = np.concatenate(Q)
        return V, Q[(Q >= 0).all(1)]


_IN_BLENDER = r'''
import bpy, bmesh, json, sys, numpy as np
work = sys.argv[sys.argv.index("--") + 1]
jobs = json.load(open(work + "/jobs.json"))
bpy.ops.wm.read_factory_settings(use_empty=True)
made = []
for n, job in enumerate(jobs["pieces"]):
    d = np.load(work + "/in%d.npz" % n)
    me = bpy.data.meshes.new("p%d" % n)
    me.from_pydata(d["V"].tolist(), [], d["Q"].tolist())
    ob = bpy.data.objects.new("p%d" % n, me)
    bpy.context.collection.objects.link(ob)
    bm = bmesh.new(); bm.from_mesh(me)
    if job["half"]:
        bmesh.ops.bisect_plane(bm, geom=bm.verts[:] + bm.edges[:] + bm.faces[:], dist=1e-4, plane_co=(0, 0, 0),
                               plane_no=(1, 0, 0), clear_inner=True)
        if job["triangles"]:  # cut down whole, so that its two sides meet
            for v in bm.verts:
                if v.co.x < 1e-3: v.co.x = 0.0
            bmesh.ops.mirror(bm, geom=bm.verts[:] + bm.edges[:] + bm.faces[:], axis="X", merge_dist=1e-3)
            bmesh.ops.recalc_face_normals(bm, faces=bm.faces[:])
    bmesh.ops.triangulate(bm, faces=bm.faces[:])
    bm.to_mesh(me); bm.free()
    if job["triangles"]:
        g = ob.vertex_groups.new(name="keep")
        co = np.empty(len(me.vertices) * 3); me.vertices.foreach_get("co", co); co = co.reshape(-1, 3)
        keep = np.zeros(len(co))
        for at, r, w in job["keep"]:
            keep = np.maximum(keep, w * np.clip(2 - np.linalg.norm(np.abs(co) * (1, 0, 0) + co * (0, 1, 1) - np.array(at), axis=1) / r, 0, 1))
        for w in np.unique(keep.round(1)):
            g.add(np.nonzero(keep.round(1) == w)[0].tolist(), float(w), "REPLACE")
        mod = ob.modifiers.new("d", "DECIMATE")
        mod.ratio = job["triangles"] * (2 if job["half"] else 1) / len(me.polygons)
        mod.use_symmetry = job["half"]; mod.symmetry_axis = "X"
        if job["keep"]:
            mod.vertex_group = "keep"; mod.invert_vertex_group = True; mod.vertex_group_factor = job["force"]
        mod.use_collapse_triangulate = True
        dg = bpy.context.evaluated_depsgraph_get()
        low = bpy.data.meshes.new_from_object(ob.evaluated_get(dg))
        ob.modifiers.clear(); ob.vertex_groups.clear(); ob.data = low; me = low
    if job["half"]:
        bm = bmesh.new(); bm.from_mesh(me)
        for v in bm.verts:
            if abs(v.co.x) < 0.25: v.co.x = 0.0
        bmesh.ops.bisect_plane(bm, geom=bm.verts[:] + bm.edges[:] + bm.faces[:], dist=1e-4, plane_co=(0, 0, 0),
                               plane_no=(1, 0, 0), clear_inner=True)
        bmesh.ops.dissolve_degenerate(bm, dist=1e-3, edges=bm.edges[:])
        bmesh.ops.delete(bm, geom=[f for f in bm.faces if all(v.co.x == 0.0 for v in f.verts)], context="FACES")
        bmesh.ops.triangulate(bm, faces=bm.faces[:])
        bm.to_mesh(me); bm.free()
    for q in list(me.attributes):
        if q.name not in ("position", ".edge_verts", ".corner_vert", ".corner_edge"):
            try: me.attributes.remove(q)
            except Exception: pass
    a = me.attributes.new("piece", "INT", "FACE"); a.data.foreach_set("value", [n] * len(me.polygons))
    me.uv_layers.new(name="uv")
    bpy.ops.object.select_all(action="DESELECT"); ob.select_set(True); bpy.context.view_layer.objects.active = ob
    bpy.ops.object.mode_set(mode="EDIT"); bpy.ops.mesh.select_all(action="SELECT")
    bpy.ops.uv.smart_project(angle_limit=job["angle"], island_margin=0.0, scale_to_bounds=False)
    bpy.ops.uv.select_all(action="SELECT"); bpy.ops.uv.average_islands_scale()
    bpy.ops.object.mode_set(mode="OBJECT")
    # to its own size, times how sharp the piece is to be
    uv = np.empty(len(me.loops) * 2); me.uv_layers["uv"].data.foreach_get("uv", uv); uv = uv.reshape(-1, 3, 2)
    e = uv[:, 1:] - uv[:, :1]; flat = np.abs(e[:, 0, 0] * e[:, 1, 1] - e[:, 0, 1] * e[:, 1, 0]).sum() / 2
    area = sum(p.area for p in me.polygons)
    uv *= job["sharp"] * (area / flat) ** 0.5 * 0.001
    me.uv_layers["uv"].data.foreach_set("uv", uv.ravel())
    made.append(ob)
bpy.ops.object.select_all(action="DESELECT")
for ob in made: ob.select_set(True)
bpy.context.view_layer.objects.active = made[0]
if len(made) > 1: bpy.ops.object.join()
ob = made[0]; me = ob.data
bpy.ops.object.mode_set(mode="EDIT"); bpy.ops.mesh.select_all(action="SELECT"); bpy.ops.uv.select_all(action="SELECT")
bpy.ops.uv.pack_islands(rotate=True, scale=True, margin_method="FRACTION", margin=jobs["margin"], shape_method="AABB")
bpy.ops.object.mode_set(mode="OBJECT")
V = np.empty(len(me.vertices) * 3); me.vertices.foreach_get("co", V)
F = np.empty(len(me.loops), int); me.loops.foreach_get("vertex_index", F)
uv = np.empty(len(me.loops) * 2); me.uv_layers["uv"].data.foreach_get("uv", uv)
piece = np.empty(len(me.polygons), int); me.attributes["piece"].data.foreach_get("value", piece)
np.savez(work + "/out.npz", V=V.reshape(-1, 3), F=F.reshape(-1, 3), uv=uv.reshape(-1, 3, 2), piece=piece)
'''


def lighten(pieces, margin=0.006):
    """[{"V", "Q" (triangles or quads), "triangles" (None: as it is), "half", "sharp", "keep", "force", "angle"}] ->
    V, F, the corners' uv (y down), and each face's piece, all packed into one picture. keep: balls (middle, radius,
    0..0.95) that hold on to more of their triangles."""
    with tempfile.TemporaryDirectory() as work:
        jobs = []
        for n, p in enumerate(pieces):
            np.savez(work + "/in%d.npz" % n, V=p["V"], Q=p["Q"])
            jobs.append({"triangles": p.get("triangles"), "half": p.get("half", False), "sharp": p.get("sharp", 1.0),
                         "keep": p.get("keep", []), "force": p.get("force", 4.0), "angle": p.get("angle", 1.35)})
        json.dump({"pieces": jobs, "margin": margin}, open(work + "/jobs.json", "w"))
        open(work + "/go.py", "w").write(_IN_BLENDER)
        run = subprocess.run([BLENDER, "-b", "--python-exit-code", "1", "-P", work + "/go.py", "--", work],
                             capture_output=True, text=True)
        if run.returncode or not os.path.exists(work + "/out.npz"):
            raise SystemExit("Blender: " + (run.stdout + run.stderr)[-3000:])
        o = np.load(work + "/out.npz")
        V, F, uv, piece = (o[k] for k in ("V", "F", "uv", "piece"))
    return V, F, np.stack([uv[..., 0], 1 - uv[..., 1]], -1), piece


class Low:
    """The light mesh: its corners made vertices, with normals (smooth over the whole mesh) and tangents."""

    def __init__(self, V, F, uv, piece, half=(), crease=None):
        flat = np.cross(V[F[:, 1]] - V[F[:, 0]], V[F[:, 2]] - V[F[:, 0]])
        self.sliver = np.linalg.norm(flat, axis=1) < 1e-6
        N = np.zeros((len(F), 3, 3))
        face = unit(flat)
        turn = np.stack([np.arccos(np.clip((unit(V[F[:, (c + 1) % 3]] - V[F[:, c]])
                                            * unit(V[F[:, (c + 2) % 3]] - V[F[:, c]])).sum(-1), -1, 1)) for c in range(3)], 1)
        if crease is None:
            sums = np.zeros_like(V)
            for c in range(3):
                np.add.at(sums, F[:, c], face * turn[:, c, None])
            N = sums[F]
        else:  # only over faces that lie within `crease` degrees of each other (one for all, or each face's own)
            close = np.cos(np.radians(np.broadcast_to(crease, len(F))))
            around = [[] for _ in V]
            for f, t in enumerate(F):
                for c in t:
                    around[c].append(f)
            for f, t in enumerate(F):
                for c in range(3):
                    fs = np.array(around[t[c]])
                    fs = fs[face[fs] @ face[f] > close[f]]
                    N[f, c] = (face[fs] * np.array([turn[g][list(F[g]).index(t[c])] for g in fs])[:, None]).sum(0)
        P = V[F]
        mid = np.isin(piece, list(half))[:, None] & (np.abs(P[..., 0]) < 1e-6)
        N[..., 0][mid] = 0
        N = unit(N)
        e1, e2 = P[:, 1] - P[:, 0], P[:, 2] - P[:, 0]
        d1, d2 = uv[:, 1] - uv[:, 0], uv[:, 2] - uv[:, 0]
        det = d1[:, 0] * d2[:, 1] - d2[:, 0] * d1[:, 1]
        T = (e1 * d2[:, 1:] - e2 * d1[:, 1:]) * np.where(det < 0, -1, 1)[:, None]
        key = np.concatenate([P.reshape(-1, 3), uv.reshape(-1, 2), N.reshape(-1, 3)], 1).round(4)
        _, first, back = np.unique(key, axis=0, return_index=True, return_inverse=True)
        back = back.reshape(-1)
        self.P, self.N, self.uv = P.reshape(-1, 3)[first], N.reshape(-1, 3)[first], uv.reshape(-1, 2)[first]
        self.F, self.face_piece, self.piece = back.reshape(-1, 3), piece, np.repeat(piece, 3)[first]
        sums = np.zeros_like(self.P)
        for c in range(3):
            np.add.at(sums, self.F[:, c], T)
        T = sums - self.N * (sums * self.N).sum(-1, keepdims=True)
        self.T = unit(np.where(np.linalg.norm(T, axis=1, keepdims=True) > 1e-9, T, np.cross(self.N, [0.3, 0.5, 0.8])))
        # which way the picture's green runs: up it, as glTF's does
        up = -(e2 * d1[:, :1] - e1 * d2[:, :1]) * np.where(det < 0, -1, 1)[:, None]
        w = np.zeros(len(self.P))
        for c in range(3):
            np.add.at(w, self.F[:, c], (np.cross(self.N[self.F[:, c]], self.T[self.F[:, c]]) * up).sum(-1))
        self.w = np.where(w < 0, -1.0, 1.0)


class Bake:
    """Each texel's place on a light mesh, and on the solid under it."""

    def __init__(self, low, size):
        self.low, self.size = low, size
        self.face = np.full((size, size), -1)
        self.bary = np.zeros((size, size, 3))
        for f, t in enumerate(low.F):
            q = low.uv[t] * size - 0.5
            lo, hi = np.maximum(np.floor(q.min(0)).astype(int) - 1, 0), np.minimum(np.ceil(q.max(0)).astype(int) + 2, size)
            a, b, c = q
            det = (b[0] - a[0]) * (c[1] - a[1]) - (c[0] - a[0]) * (b[1] - a[1])
            if abs(det) < 1e-9 or (hi <= lo).any():
                continue
            y, x = np.mgrid[lo[1]:hi[1], lo[0]:hi[0]]
            v = ((x - a[0]) * (c[1] - a[1]) - (c[0] - a[0]) * (y - a[1])) / det
            w = ((b[0] - a[0]) * (y - a[1]) - (x - a[0]) * (b[1] - a[1])) / det
            on = (v >= -1e-6) & (w >= -1e-6) & (v + w <= 1 + 1e-6)
            self.face[y[on], x[on]] = f
            self.bary[y[on], x[on]] = np.stack([1 - v - w, v, w], -1)[on]
        self.on = self.face >= 0
        t, b = low.F[self.face[self.on]], self.bary[self.on][..., None]
        self.P = (low.P[t] * b).sum(1)
        self.N = unit((low.N[t] * b).sum(1))
        self.T = unit((low.T[t] * b).sum(1))
        self.B = unit(((np.cross(low.N, low.T) * low.w[:, None])[t] * b).sum(1))
        self.piece = low.face_piece[self.face[self.on]]

    def onto(self, solid, where, reach=2.0, scale=1.0, among=()):
        """The solid's own place, normal and shade for the texels `where`: how open to the sky a place is, and how far
        it lies in from (or stands out from, less than 0) what is round it, with its detail and without. scale: the size of what casts shade.
        among: other solids, which shade it too."""
        p0, n0 = self.P[where], self.N[where]
        t = np.zeros(len(p0))
        going = np.arange(len(t))
        for _ in range(14):  # those that are not there yet
            d = solid.far(p0[going] + n0[going] * t[going, None])
            new = np.clip(t[going] - 0.8 * d, -reach, reach)
            still = np.abs(new - t[going]) > 0.004 * scale
            t[going] = new
            going = going[still]
            if not len(going):
                break
        p = p0 + n0 * t[:, None]
        n = solid.slope(p, solid.fine, 0.05 * scale)
        smooth = solid.slope(p)
        n = np.where(((n * n0).sum(-1) > 0.05)[:, None], n, n0)
        shut = np.zeros(len(p))
        for k, far in enumerate((0.4, 0.9, 1.8, 3.2, 5.5)):
            far *= scale
            q = p + smooth * far
            shut += np.clip(far - np.min([s.far(q) for s in (solid, *among)], axis=0), 0, far) / far * 0.75 ** k
        e = 0.35 * scale
        lies = [(sum(f(p + e * a) + f(p - e * a) for a in np.eye(3)) - 6 * f(p)) / e for f in (solid.fine, solid.far)]
        return p, n, np.clip(1 - 0.42 * shut, 0, 1), lies[0], lies[1]

    def fill(self, values, ground=0.0):
        """A picture from the texels' values, run on past the islands' edges."""
        values = np.asarray(values, float)
        out = np.full((self.size, self.size) + values.shape[1:], ground, float)
        out[self.on] = values
        at = distance_transform_edt(~self.on, return_distances=False, return_indices=True)
        return out[tuple(at)]

    def normals(self, n):
        """The picture of the texels' normals. The three ways it is told in are the shader's: each interpolated by
        itself, so not quite square to each other, which matters on a mesh this light."""
        ways = np.stack([self.T, self.B, self.N], -1)
        ways = np.where((np.abs(np.linalg.det(ways)) > 0.05)[:, None, None], ways, np.stack(
            [self.T, unit(np.cross(self.N, self.T)) * np.sign((np.cross(self.N, self.T) * self.B).sum(-1, keepdims=True)), self.N], -1)
            + 1e-6 * np.eye(3))
        local = np.linalg.solve(ways, n[..., None])[..., 0]
        local[:, 2] = np.maximum(local[:, 2], 0.05)
        return self.fill(unit(local) * 127.5 + 127.5, 128.0)


def picture(a):
    from PIL import Image
    return Image.fromarray(np.clip(np.asarray(a) + 0.5, 0, 255).astype(np.uint8))


_TYPES = {"f4": 5126, "u2": 5123, "u1": 5121}
_READ = {5126: "f4", 5123: "u2", 5121: "u1", 5125: "u4"}
_WIDE = {"SCALAR": 1, "VEC2": 2, "VEC3": 3, "VEC4": 4, "MAT4": 16}


class Glb:
    def __init__(self, data):
        n = struct.unpack("<I", data[12:16])[0]
        self.json, self.bin = json.loads(data[20:20 + n]), data[28 + n:]

    def read(self, i):
        a = self.json["accessors"][i]
        v = self.json["bufferViews"][a["bufferView"]]
        n = _WIDE[a["type"]]
        return np.frombuffer(self.bin, _READ[a["componentType"]], a["count"] * n,
                             v.get("byteOffset", 0) + a.get("byteOffset", 0)).reshape(a["count"], n)

    def rest(self):
        """The bones' names and rest places, each (rotation's columns its axes, place), in the skin's order."""
        skin = self.json["skins"][0]
        M = np.linalg.inv(self.read(skin["inverseBindMatrices"]).reshape(-1, 4, 4).transpose(0, 2, 1).astype(float))
        return [self.json["nodes"][j]["name"] for j in skin["joints"]], [(m[:3, :3], m[:3, 3]) for m in M]


def write_glb(path, old, low, joints, weights, material, images, shapes=None):
    """old (a Glb) with low for its mesh. material: glTF's; images: the files it names, beside the .glb.
    shapes: {name: (how far each vertex moves, how its normal changes)}, for the game to blend in."""
    j = {k: v for k, v in old.json.items() if k not in ("accessors", "bufferViews", "buffers", "meshes", "materials",
                                                        "textures", "images")}
    j = json.loads(json.dumps(j))
    j["accessors"], j["bufferViews"], blob = [], [], bytearray()

    def put(a, kind, target=None, bounds=False):
        a = np.ascontiguousarray(a)
        blob.extend(b"\0" * (-len(blob) % 4))
        view = {"buffer": 0, "byteOffset": len(blob), "byteLength": a.nbytes}
        if target:
            view["target"] = target
        j["bufferViews"].append(view)
        blob.extend(a.tobytes())
        acc = {"bufferView": len(j["bufferViews"]) - 1, "componentType": _TYPES[a.dtype.str[1:]], "count": len(a), "type": kind}
        if bounds:
            acc["min"], acc["max"] = a.reshape(len(a), -1).min(0).tolist(), a.reshape(len(a), -1).max(0).tolist()
        j["accessors"].append(acc)
        return len(j["accessors"]) - 1
    f = np.float32
    at = {"POSITION": put(low.P.astype(f), "VEC3", 34962, True), "NORMAL": put(low.N.astype(f), "VEC3", 34962),
          "TANGENT": put(np.concatenate([low.T, low.w[:, None]], 1).astype(f), "VEC4", 34962),
          "TEXCOORD_0": put(low.uv.astype(f), "VEC2", 34962),
          "JOINTS_0": put(joints.astype(np.uint8), "VEC4", 34962), "WEIGHTS_0": put(weights.astype(f), "VEC4", 34962)}
    faces = put(low.F.astype(np.uint16).ravel(), "SCALAR", 34963)
    j["meshes"] = [{"name": old.json["meshes"][0]["name"], "primitives": [{"attributes": at, "indices": faces, "material": 0}]}]
    if shapes:
        j["meshes"][0]["primitives"][0]["targets"] = [{"POSITION": put(move.astype(f), "VEC3", 34962, True),
                                                       "NORMAL": put(turn.astype(f), "VEC3", 34962)} for move, turn in shapes.values()]
        j["meshes"][0].update(weights=[0.0] * len(shapes), extras={"targetNames": list(shapes)})
    j["materials"], j["images"] = [material], [{"uri": i, "mimeType": "image/jpeg" if i.endswith(".jpg") else "image/png"} for i in images]
    j["textures"] = [{"sampler": 0, "source": i} for i in range(len(images))]
    kept = {}

    def keep(i):
        if i not in kept:
            a = old.json["accessors"][i]
            kept[i] = put(old.read(i), a["type"], bounds="min" in a)
        return kept[i]
    j["skins"][0]["inverseBindMatrices"] = keep(old.json["skins"][0]["inverseBindMatrices"])
    for a in j.get("animations", []):
        for s in a["samplers"]:
            s["input"], s["output"] = keep(s["input"]), keep(s["output"])
    blob.extend(b"\0" * (-len(blob) % 4))
    j["buffers"] = [{"byteLength": len(blob)}]
    text = json.dumps(j, separators=(",", ":")).encode()
    text += b" " * (-len(text) % 4)
    with open(path, "wb") as out:
        out.write(struct.pack("<4sII", b"glTF", 2, 28 + len(text) + len(blob)))
        out.write(struct.pack("<I4s", len(text), b"JSON") + text + struct.pack("<I4s", len(blob), b"BIN\0") + blob)
