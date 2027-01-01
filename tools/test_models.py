#!/usr/bin/env python3
"""Checks the lifeboat and the soldiers' faces, as tools/model_art.py makes them, for what shows as gaps and slivers:

    python3 tools/test_models.py

The boat is looked at from all round: wherever the nearest of it is the back of a triangle, which the game leaves out,
there is a hole. Over his face and jaw the light has to run on from each triangle to the next, or they show as slivers.
And neither is imported with levels of detail: the boat's came apart, and his left out his eyes. Needs numpy.
"""
import os
import sys

import numpy as np

sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
from sculpt import Glb, unit  # noqa: E402

MODELS = os.path.join(os.path.dirname(os.path.dirname(os.path.abspath(__file__))), "assets/models")
W, H = 240, 180
HEAD, JAW = 8, 11  # his bones
SEEN = 0.15  # how much nearer a back must be than a front to be a hole: less is where two sides meet
HOLES = 0.002  # of the picture: an edge seen end on gives a stray pixel
BREAK = 40  # degrees


def model(name):
    """A model in assets/models: its vertices, triangles, and each vertex's normal and first bone."""
    glb = Glb(open(os.path.join(MODELS, name), "rb").read())
    part = glb.json["meshes"][0]["primitives"][0]
    at = part["attributes"]
    return (np.array(glb.read(at["POSITION"]), float), np.array(glb.read(part["indices"])).reshape(-1, 3).astype(int),
            np.array(glb.read(at["NORMAL"]), float), np.array(glb.read(at["JOINTS_0"]))[:, 0])


def holes(V, F, eye, at):
    """How much of a picture of it shows the back of a triangle with no front before it."""
    ahead = unit(np.array(at, float) - eye)
    right = unit(np.cross(ahead, (0, 0, 1)))
    q, far = V - eye, H / 2 / np.tan(np.radians(22))
    z = q @ ahead
    x, y = W / 2 + far * (q @ right) / z, H / 2 - far * (q @ np.cross(right, ahead)) / z
    normal = np.cross(V[F[:, 1]] - V[F[:, 0]], V[F[:, 2]] - V[F[:, 0]])
    front = ((V[F].mean(1) - eye) * normal).sum(1) < 0
    nearest = np.full((2, H, W), np.inf)
    for t, side in zip(F, front.astype(int)):
        if z[t].min() <= 1:
            continue
        (ax, bx, cx), (ay, by, cy) = x[t], y[t]
        whole = (bx - ax) * (cy - ay) - (by - ay) * (cx - ax)
        x0, x1 = max(int(x[t].min()), 0), min(int(x[t].max()) + 1, W)
        y0, y1 = max(int(y[t].min()), 0), min(int(y[t].max()) + 1, H)
        if abs(whole) < 1e-9 or x0 >= x1 or y0 >= y1:
            continue
        X, Y = np.meshgrid(np.arange(x0, x1) + 0.5, np.arange(y0, y1) + 0.5)
        b = ((X - ax) * (cy - ay) - (Y - ay) * (cx - ax)) / whole
        c = ((bx - ax) * (Y - ay) - (by - ay) * (X - ax)) / whole
        on = (b >= 0) & (c >= 0) & (b + c <= 1)
        away = 1 / np.where(on, (1 - b - c) / z[t[0]] + b / z[t[1]] + c / z[t[2]], 1)
        part = nearest[side, y0:y1, x0:x1]
        part[on] = np.minimum(part, away)[on]
    return (nearest[0] < nearest[1] - SEEN).mean()


def breaks(V, F, N):
    """(edges between two triangles that face more than BREAK apart along them, all edges between two)."""
    along, broken, edges = {}, 0, 0
    for t in F:
        for a, b in zip(t, np.roll(t, -1)):
            one, two = tuple(V[a].round(3)), tuple(V[b].round(3))
            if (two, one) in along:
                c, d = along[two, one]
                edges += 1
                broken += min(N[a] @ N[d], N[b] @ N[c]) < np.cos(np.radians(BREAK))
            along[one, two] = a, b
    return broken, edges


def main():
    fails = 0

    def check(ok, what):
        nonlocal fails
        print("%s: %s" % ("ok" if ok else "FAIL", what))
        fails += not ok

    V, F, _, _ = model("Lifeboat/lifeboat.glb")
    worst = (0, 0, 0)
    for up, out in ((8, 260), (25, 200), (55, 200)):
        for round_ in range(0, 360, 30):
            a, e = np.radians((round_, up))
            middle = np.array((17, 0, 22.0))
            eye = middle + out * np.array((np.cos(a) * np.cos(e), np.sin(a) * np.cos(e), np.sin(e)))
            worst = max(worst, (holes(V, F, eye, middle), round_, up))
    check(worst[0] < HOLES, "the lifeboat has no holes (at most %.2f%% of a picture, from %d degrees round and %d up)" % (
        worst[0] * 100, *worst[1:]))

    V, F, N, bone = model("Soldier/soldier.glb")
    for what, its, low, high in (("jaw", JAW, 82.9, 86.0), ("face", HEAD, 87.0, 92.5)):
        mid = V[F].mean(1)
        # what shows between the sides of his helm
        on = (bone[F] == its).all(1) & (np.abs(mid[:, 0]) < 3.5) & (mid[:, 1] < -2.8) & (mid[:, 2] > low) & (mid[:, 2] < high)
        on &= unit(N[F].mean(1))[:, 1] < -0.3
        broken, edges = breaks(V, F[on], N)
        check(edges and not broken, "the light runs on over his %s (broken at %d of %d edges)" % (what, broken, edges))

    for name in ("Lifeboat/lifeboat", "Soldier/soldier"):
        text = open(os.path.join(MODELS, name + ".glb.import")).read()
        check("meshes/generate_lods=false" in text, "%s is imported whole" % name)
    print("%d failed" % fails)
    return 1 if fails else 0


if __name__ == "__main__":
    sys.exit(main())
