#!/usr/bin/env python3
"""The soldier's walk and run, made here rather than kept from 1998:
    python3 tools/gait.py            # puts them in assets/models/Soldier/soldier.glb
    python3 tools/gait.py --check    # they are what this makes

The 1998 walk took quick 27 cm steps with the body held still (no rise and fall, no turn of the hips, arms
held bent), and the run kept the hips at one height all the way round, so he never left the ground. Here
each foot is placed and rolled from heel to toe, the body rises and falls over it, the hips turn and drop
with the legs and the chest turns against them, and the arms swing from the shoulder; the legs reach their
feet by IK. Both go across the ground exactly as fast as soldier.gd moves him (WALK_SPEED, RUN_SPEED), so
the feet don't slide (tools/test_soldier_stride.gd).

Everything else about the model (its bones, its other animations) stays the original's: model_art.py
writes the soldier from the original and then calls put() here. Only numpy is needed.
"""
import json
import os
import struct
import subprocess
import sys

import numpy as np

ROOT = os.path.dirname(os.path.dirname(os.path.abspath(__file__)))
PATH = "assets/models/Soldier/soldier.glb"
FIRST = "9aae73a"  # the last commit with the original models (model_art.py's)
UNIT = 0.018  # metres in one of the model's units (soldier.tscn)
RATE = 30  # keys a second

# The model's own axes: it stands along +Z and faces -Y, its left hand at +X.
UP, FWD, LEFT = np.array((0, 0, 1.0)), np.array((0, -1.0, 0)), np.array((1.0, 0, 0))

# Its foot, from the ankle: the ball (what the stride test looks at) and the back of the heel, in metres.
BALL, HEEL = 0.10, 0.045

# How each goes. Lengths in metres, angles in degrees; phase 0 is the left heel coming down.
WALK = dict(
    name="walk", speed=0.5625, cycle=1.5,  # 0.42 m steps, 80 a minute: how people walk this slowly
    stance=0.62,  # of the cycle each foot is down: both are, for a while, at each step
    under=-0.02,  # where the ankle is at mid-stance, ahead of the hips
    width=0.005,  # each foot this far out from under its hip
    strike=14, push=24, heel_off=0.55, flat_from=0.14,  # toe up as the heel lands, down as it leaves
    lift=0.045, lift_at=0.35, swing_toe=8,  # the swinging foot's rise, and how far its toe drops on the way
    bob=0.011, bob_low="both", sway=0.016, yaw=5, roll=3.5, lean=3, counter=1.3,
    arm=14, arm_bias=0, arm_lag=0.04, elbow=10, elbow_swing=14, spread=9, inward=0.05, palm=90,
    knee=4, reach=0.997, head=0.25,
)
RUN = dict(
    name="run", speed=2.375, cycle=0.75,  # 0.89 m steps, 160 a minute
    stance=0.33,  # less than half: he is off the ground between steps
    under=-0.07, width=-0.02,
    strike=7, push=42, heel_off=0.42, flat_from=0.1,
    lift=0.27, lift_at=0.38, swing_toe=22,
    bob=0.022, bob_low="stance", sway=0.008, yaw=8, roll=4, lean=9, counter=1.6,
    arm=26, arm_bias=-12, arm_lag=0.03, elbow=90, elbow_swing=20, spread=11, inward=0.4, palm=90,
    knee=30, reach=0.992, head=0.3,
)
GAITS = (WALK, RUN)


# glTF in and out.

_COMPONENTS = {5126: np.float32, 5123: np.uint16, 5125: np.uint32, 5121: np.uint8, 5122: np.int16, 5120: np.int8}
_WIDE = {"SCALAR": 1, "VEC2": 2, "VEC3": 3, "VEC4": 4, "MAT4": 16}


class Glb:
    def __init__(self, data):
        n = struct.unpack("<I", data[12:16])[0]
        self.json, self.bin = json.loads(data[20:20 + n]), data[28 + n:]

    def read(self, i):
        a = self.json["accessors"][i]
        v = self.json["bufferViews"][a["bufferView"]]
        k = _WIDE[a["type"]]
        dtype = _COMPONENTS[a["componentType"]]
        stride = v.get("byteStride", 0)
        start = v.get("byteOffset", 0) + a.get("byteOffset", 0)
        if stride and stride != k * np.dtype(dtype).itemsize:
            rows = [np.frombuffer(self.bin, dtype, k, start + r * stride) for r in range(a["count"])]
            return np.array(rows)
        return np.frombuffer(self.bin, dtype, a["count"] * k, start).reshape(a["count"], k)

    def bytes(self):
        j = json.dumps(self.json, separators=(",", ":")).encode()
        j += b" " * (-len(j) % 4)
        b = self.bin + b"\0" * (-len(self.bin) % 4)
        out = struct.pack("<III", 0x46546C67, 2, 12 + 8 + len(j) + 8 + len(b))
        return out + struct.pack("<II", len(j), 0x4E4F534A) + j + struct.pack("<II", len(b), 0x004E4942) + b


def with_animations(glb, made):
    """A copy of glb whose animations named in made ({name: (times, {node: (places, rotations)})}) are those.
    Every accessor is written afresh, tightly, and the old animations' are left out."""
    j = json.loads(json.dumps(glb.json))
    dropped = set()
    for anim in j.get("animations", []):
        if anim["name"] in made:
            for s in anim["samplers"]:
                dropped.update((s["input"], s["output"]))
    used = set()
    for anim in j.get("animations", []):
        if anim["name"] not in made:
            for s in anim["samplers"]:
                used.update((s["input"], s["output"]))
    kept = [i for i in range(len(j["accessors"])) if i not in dropped or i in used]
    blob, views, accessors, remap = bytearray(), [], [], {}

    def put(a, acc, target=None):
        a = np.ascontiguousarray(a)
        blob.extend(b"\0" * (-len(blob) % 4))
        view = {"buffer": 0, "byteOffset": len(blob), "byteLength": a.nbytes}
        if target:
            view["target"] = target
        views.append(view)
        blob.extend(a.tobytes())
        acc = dict(acc, bufferView=len(views) - 1)
        acc.pop("byteOffset", None)
        accessors.append(acc)
        return len(accessors) - 1

    for i in kept:
        old = j["accessors"][i]
        remap[i] = put(glb.read(i), old, glb.json["bufferViews"][old["bufferView"]].get("target"))
    for image in j.get("images", []):  # pictures kept in the file itself
        if "bufferView" in image:
            v = glb.json["bufferViews"][image["bufferView"]]
            data = glb.bin[v.get("byteOffset", 0):v.get("byteOffset", 0) + v["byteLength"]]
            blob.extend(b"\0" * (-len(blob) % 4))
            views.append({"buffer": 0, "byteOffset": len(blob), "byteLength": len(data)})
            blob.extend(data)
            image["bufferView"] = len(views) - 1

    def fix(x):
        if isinstance(x, dict):
            for k, v in x.items():
                if k in ("input", "output", "indices", "inverseBindMatrices") and isinstance(v, int):
                    x[k] = remap.get(v, v)
                elif k in ("attributes",) or (k == "targets" and isinstance(v, list)):
                    if isinstance(v, dict):
                        for a in v:
                            v[a] = remap[v[a]]
                    else:
                        for t in v:
                            for a in t:
                                t[a] = remap[t[a]]
                else:
                    fix(v)
        elif isinstance(x, list):
            for v in x:
                fix(v)
    for key in ("meshes", "skins", "animations"):
        fix(j.get(key, []))
    for anim in j.get("animations", []):
        if anim["name"] not in made:
            continue
        times, tracks = made[anim["name"]]
        t = put(times.astype(np.float32)[:, None], {"componentType": 5126, "count": len(times), "type": "SCALAR",
                                                     "min": [float(times[0])], "max": [float(times[-1])]})
        anim["channels"], anim["samplers"] = [], []
        for node in sorted(tracks):
            for path, values in zip(("translation", "rotation"), tracks[node]):
                out = put(values.astype(np.float32), {"componentType": 5126, "count": len(values),
                                                      "type": "VEC3" if path == "translation" else "VEC4"})
                anim["samplers"].append({"input": t, "output": out, "interpolation": "LINEAR"})
                anim["channels"].append({"sampler": len(anim["samplers"]) - 1, "target": {"node": node, "path": path}})
    j["accessors"], j["bufferViews"] = accessors, views
    j["buffers"] = [{"byteLength": len(blob)}]
    out = Glb.__new__(Glb)
    out.json, out.bin = j, bytes(blob)
    return out


# Turns: 3x3 matrices, and glTF's quaternions (x, y, z, w) at the edges.

def from_q(q):
    x, y, z, w = q / np.linalg.norm(q)
    return np.array([[1 - 2 * (y * y + z * z), 2 * (x * y - z * w), 2 * (x * z + y * w)],
                     [2 * (x * y + z * w), 1 - 2 * (x * x + z * z), 2 * (y * z - x * w)],
                     [2 * (x * z - y * w), 2 * (y * z + x * w), 1 - 2 * (x * x + y * y)]])


def to_q(m):
    t = np.trace(m)
    if t > 0:
        s = np.sqrt(t + 1) * 2
        q = ((m[2, 1] - m[1, 2]) / s, (m[0, 2] - m[2, 0]) / s, (m[1, 0] - m[0, 1]) / s, s / 4)
    elif m[0, 0] > m[1, 1] and m[0, 0] > m[2, 2]:
        s = np.sqrt(1 + m[0, 0] - m[1, 1] - m[2, 2]) * 2
        q = (s / 4, (m[0, 1] + m[1, 0]) / s, (m[0, 2] + m[2, 0]) / s, (m[2, 1] - m[1, 2]) / s)
    elif m[1, 1] > m[2, 2]:
        s = np.sqrt(1 + m[1, 1] - m[0, 0] - m[2, 2]) * 2
        q = ((m[0, 1] + m[1, 0]) / s, s / 4, (m[1, 2] + m[2, 1]) / s, (m[0, 2] - m[2, 0]) / s)
    else:
        s = np.sqrt(1 + m[2, 2] - m[0, 0] - m[1, 1]) * 2
        q = ((m[0, 2] + m[2, 0]) / s, (m[1, 2] + m[2, 1]) / s, s / 4, (m[1, 0] - m[0, 1]) / s)
    q = np.array(q)
    return q / np.linalg.norm(q)


def turn(axis, degrees):
    axis = np.asarray(axis, float) / np.linalg.norm(axis)
    a = np.radians(degrees)
    k = np.array([[0, -axis[2], axis[1]], [axis[2], 0, -axis[0]], [-axis[1], axis[0], 0]])
    return np.eye(3) + np.sin(a) * k + (1 - np.cos(a)) * k @ k


def frame(a, h):
    """Columns: a, h made square to it, and the third."""
    a = a / np.linalg.norm(a)
    h = h - a * (a @ h)
    h = h / np.linalg.norm(h)
    return np.stack([a, h, np.cross(a, h)], 1)


def aim(local_axis, local_side, axis, side):
    """The turn that takes a bone's own axis and side to these."""
    return frame(axis, side) @ frame(local_axis, local_side).T


def unit(v):
    return v / np.linalg.norm(v)


def blend(a, b, t):
    """Between two turns, t of the way from a to b."""
    qa, qb = to_q(a), to_q(b)
    if qa @ qb < 0:
        qb = -qb
    return from_q(qa * (1 - t) + qb * t)


def smooth(x):
    x = np.clip(x, 0.0, 1.0)
    return x * x * (3 - 2 * x)


def hermite(p0, p1, m0, m1, u):
    u2, u3 = u * u, u * u * u
    return (2 * u3 - 3 * u2 + 1) * p0 + (u3 - 2 * u2 + u) * m0 + (-2 * u3 + 3 * u2) * p1 + (u3 - u2) * m1


# The skeleton.

class Body:
    def __init__(self, glb):
        self.glb = glb
        nodes = glb.json["nodes"]
        self.names = [n.get("name", "") for n in nodes]
        self.parent = {c: i for i, n in enumerate(nodes) for c in n.get("children", [])}
        self.T = [np.array(n.get("translation", (0, 0, 0)), float) for n in nodes]
        self.R = [from_q(np.array(n.get("rotation", (0, 0, 0, 1)), float)) for n in nodes]
        self.at = {n: i for i, n in enumerate(self.names)}

    def sample(self, name, t):
        """The original animation's local places and turns at t seconds."""
        anim = next(a for a in self.glb.json["animations"] if a["name"] == name)
        T, R = list(self.T), list(self.R)
        for ch in anim["channels"]:
            s = anim["samplers"][ch["sampler"]]
            times, values = self.glb.read(s["input"])[:, 0], self.glb.read(s["output"])
            t = min(max(t, times[0]), times[-1])
            k = int(np.clip(np.searchsorted(times, t) - 1, 0, len(times) - 2))
            f = (t - times[k]) / (times[k + 1] - times[k]) if times[k + 1] > times[k] else 0.0
            a, b = values[k].astype(float), values[k + 1].astype(float)
            node = ch["target"]["node"]
            if ch["target"]["path"] == "translation":
                T[node] = a * (1 - f) + b * f
            elif ch["target"]["path"] == "rotation":
                R[node] = blend(from_q(a), from_q(b), f)
        return T, R

    def world(self, T, R):
        WT, WR = [None] * len(T), [None] * len(T)
        for i in range(len(T)):
            p = self.parent.get(i)
            if p is None:
                WT[i], WR[i] = T[i], R[i]
            else:
                WT[i], WR[i] = WT[p] + WR[p] @ T[i], WR[p] @ R[i]
        return WT, WR

    def length(self, name):
        return np.linalg.norm(self.T[self.at[name]])


SIDES = {"L": 1.0, "R": -1.0}  # which way is out, along LEFT


class Gait:
    def __init__(self, body, g):
        self.b, self.g = body, g
        at = body.at
        self.bip, self.spine = at["Bip01"], at["Bip01 Spine"]
        self.chest = [at["Bip01 Spine1"], at["Bip01 Spine2"], at["Bip01 Spine3"]]
        self.neck, self.head = at["Bip01 Neck"], at["Bip01 Head"]
        self.thigh_len = body.length("Bip01 L Leg1")
        self.shin_len = body.length("Bip01 L Foot")
        self.speed = g["speed"] / UNIT  # units a second
        self.cycle = g["cycle"]

        # What the original gives: hands, collar bones and the like as its walk has them at its start; and
        # each limb's bend, and each foot lying flat, to put the new ones' twists and soles by.
        self.T0, self.R0 = body.sample("walk", 0.0)
        self.rest_world = body.world(body.T, body.R)
        self.legs, self.arms = {}, {}
        for side in SIDES:
            hip, knee, ankle = (at["Bip01 %s %s" % (side, n)] for n in ("Leg", "Leg1", "Foot"))
            best, bent = None, -1.0
            for t in np.linspace(0, 0.96, 25):  # the original walk where this knee is bent most: its hinge shows
                WT, WR = body.world(*body.sample("walk", t))
                a, c = unit(WT[knee] - WT[hip]), unit(WT[ankle] - WT[knee])
                if np.arccos(np.clip(a @ c, -1, 1)) > bent:
                    bent, best = np.arccos(np.clip(a @ c, -1, 1)), (WT, WR, a, c)
            WT, WR, a, c = best
            hinge = unit(np.cross(a, c))
            flat, lowest = None, np.inf  # its foot flattest on the floor: lowest, over the whole walk
            for t in np.linspace(0, 0.96, 49):
                WTf, WRf = body.world(*body.sample("walk", t))
                if WTf[ankle][2] < lowest:
                    lowest, flat = WTf[ankle][2], WRf[ankle]
            self.legs[side] = dict(hip=hip, knee=knee, ankle=ankle, height=lowest,
                                   thigh=(WR[hip].T @ a, WR[hip].T @ hinge), shin=(WR[knee].T @ c, WR[knee].T @ hinge),
                                   flat=flat)
            upper, fore, hand = (at["Bip01 %s %s" % (side, n)] for n in ("Arm1", "Arm2", "Hand"))
            WT, WR = body.world(self.T0, self.R0)
            a, c = unit(WT[fore] - WT[upper]), unit(WT[hand] - WT[fore])
            hinge = unit(np.cross(a, c))
            self.arms[side] = dict(upper=upper, fore=fore, up=(WR[upper].T @ a, WR[upper].T @ hinge),
                                   down=(WR[fore].T @ c, WR[fore].T @ hinge))
        self.drop = 0.0  # how much lower than its rest his hips go, found by settle()
        self.settle()

    # Where each thing is at phase p (0 to 1 over the cycle).

    def body_motion(self, p):
        g = self.g
        stance = g["stance"]
        # lowest while both feet are down (walking), or as the foot under him takes his weight (running)
        low = (stance - 0.5) / 2 if g["bob_low"] == "both" else stance / 2
        bob = -g["bob"] * np.cos(4 * np.pi * (p - low))
        sway = g["sway"] * np.cos(2 * np.pi * (p - stance / 2))  # over the foot that is down
        yaw = -g["yaw"] * np.cos(2 * np.pi * p)  # the swinging leg's hip goes forward with it
        roll = -g["roll"] * np.cos(2 * np.pi * (p - stance * 0.35))  # the swinging side drops
        return bob / UNIT, sway / UNIT, yaw, roll

    def foot(self, side, p):
        """The ankle's place and the foot's turn (its toe up, degrees) at phase p."""
        g, leg = self.g, self.legs[side]
        q = (p - (0.0 if side == "L" else 0.5)) % 1.0
        stance, cyc = g["stance"], self.cycle
        ground = self.speed * stance * cyc  # how far a foot goes back under him while down
        hip_x = self.rest_world[0][leg["hip"]][0]
        x = hip_x + SIDES[side] * g["width"] / UNIT
        ahead = -self.rest_world[0][self.bip][1] + g["under"] / UNIT  # along FWD, of the ankle at mid-stance
        h0, ball, heel = leg["height"], BALL / UNIT, HEEL / UNIT

        def down(s):
            """Ankle and toe-up at s through the stance."""
            fwd = ahead + ground * (0.5 - s)  # of the ankle, were the foot flat
            if s < g["flat_from"]:
                pitch = g["strike"] * (1 - smooth(s / g["flat_from"]))
                pivot = np.array((x, -(fwd - heel), 0.0))  # its heel on the floor
                offset = np.array((0, -heel, h0))
            elif s > g["heel_off"]:
                pitch = -g["push"] * smooth((s - g["heel_off"]) / (1 - g["heel_off"])) ** 1.15
                pivot = np.array((x, -(fwd + ball), 0.0))  # the ball of it
                offset = np.array((0, ball, h0))
            else:
                return np.array((x, -fwd, h0)), 0.0
            return pivot + turn(LEFT, -pitch) @ offset, pitch

        if q < stance:
            return down(q / stance)
        u = (q - stance) / (1 - stance)
        (a, pa), (b, pb) = down(1.0), down(0.0)
        # forward, leaving and landing as fast as the ground goes by
        m = -self.speed * (1 - stance) * cyc
        fwd = hermite(-a[1], -b[1], m, m, u)
        rise = g["lift"] / UNIT * np.sin(np.pi * u ** (np.log(0.5) / np.log(g["lift_at"]))) ** 1.3  # highest at lift_at
        z = a[2] * (1 - smooth(u)) + b[2] * smooth(u) + rise
        # the toe hangs lower as the foot leaves, then comes up to land on the heel
        dip = -g["swing_toe"] * np.sin(np.pi * min(u / 0.6, 1.0)) if u < 0.6 else 0.0
        pitch = pa * (1 - smooth(u / 0.55)) + pb * smooth((u - 0.35) / 0.65) + dip
        return np.array((x, -fwd, z)), pitch

    def pose(self, p, drop=None):
        """Every bone's local place and turn at phase p; and how far each leg was asked to reach."""
        g, b = self.g, self.b
        drop = self.drop if drop is None else drop
        T, R = [t.copy() for t in self.T0], [r.copy() for r in self.R0]
        for i in range(len(T)):  # the spine, neck and head stand as they do at rest; legs and arms are made below
            T[i] = b.T[i].copy()
            if i in (self.bip, self.spine, self.neck, self.head) or i in self.chest or b.names[i].startswith("Bip01 Pelvis") \
                    or b.names[i].endswith(" Hand"):  # the wrist straight, as at rest
                R[i] = b.R[i].copy()
        bob, sway, yaw, roll = self.body_motion(p)
        T[self.bip] = b.T[self.bip] + UP * (bob - drop) + LEFT * sway
        hips = turn(UP, yaw) @ turn(FWD, -roll) @ turn(LEFT, g["lean"])
        R[self.bip] = hips @ b.R[self.bip]
        WT, WR = [None] * len(T), [None] * len(T)
        reach = {}

        def place(i):
            par = b.parent.get(i)
            if par is None:
                WT[i], WR[i] = T[i], R[i]
            else:
                WT[i], WR[i] = WT[par] + WR[par] @ T[i], WR[par] @ R[i]

        def set_world(i, want):
            par = b.parent.get(i)
            R[i] = (WR[par].T if par is not None else np.eye(3)) @ want
            place(i)

        arm_of = {v["upper"]: (s, v) for s, v in self.arms.items()}
        leg_of = {v["hip"]: (s, v) for s, v in self.legs.items()}
        for i in range(len(T)):
            place(i)
            if i in self.chest:  # the chest turns against the hips, and stays upright over them
                share = 1.0 / len(self.chest)
                undo = turn(UP, -yaw * g["counter"] * share) @ turn(FWD, roll * 0.8 * share)
                set_world(i, undo @ WR[i])
            elif i == self.neck:
                set_world(i, turn(LEFT, -g["lean"] * 0.35) @ WR[i])
            elif i == self.head:  # looks where he goes, taking a little of the body's swing
                still = turn(LEFT, 2.0) @ self.rest_world[1][i]
                set_world(i, blend(still, WR[i], g["head"]))
            elif i in arm_of:
                side, arm = arm_of[i]
                self.swing_arm(side, arm, p, WT, WR, set_world)
            elif i in leg_of:
                side, leg = leg_of[i]
                reach[side] = self.step(side, leg, p, WT, WR, set_world)
        return T, R, reach

    def swing_arm(self, side, arm, p, WT, WR, set_world):
        g = self.g
        out = LEFT * SIDES[side]
        # forward as the other leg is: the left arm with the right heel (phase 0.5)
        lead = 0.5 if side == "L" else 0.0
        swing = g["arm_bias"] + g["arm"] * np.cos(2 * np.pi * (p - lead - g["arm_lag"]))
        hang = turn(LEFT, -swing) @ -UP  # forward is a turn the other way about LEFT
        a = unit(hang + out * np.tan(np.radians(g["spread"])))
        ahead = max(0.0, swing - g["arm_bias"]) / g["arm"]
        bend = g["elbow"] + g["elbow_swing"] * ahead
        toward = unit(FWD - out * g["inward"])
        toward = unit(toward - a * (a @ toward))
        c = unit(np.cos(np.radians(bend)) * a + np.sin(np.radians(bend)) * toward)
        hinge = np.cross(a, c) if bend > 1 else np.cross(a, toward)
        set_world(arm["upper"], aim(*arm["up"], a, hinge))
        set_world(arm["fore"], turn(c, g["palm"] * SIDES[side]) @ aim(*arm["down"], c, hinge))  # palm to the thigh

    def step(self, side, leg, p, WT, WR, set_world):
        ankle, pitch = self.foot(side, p)
        hip = WT[leg["hip"]]
        a, c = self.thigh_len, self.shin_len
        way = ankle - hip
        d = np.linalg.norm(way)
        asked = d / (a + c)
        d = np.clip(d, abs(a - c) + 1e-3, (a + c) * 0.9999)
        along = way / np.linalg.norm(way)
        pole = FWD - along * (along @ FWD)
        pole = unit(pole)
        cos_hip = (a * a + d * d - c * c) / (2 * a * d)
        knee = hip + a * (cos_hip * along + np.sqrt(max(0.0, 1 - cos_hip * cos_hip)) * pole)
        up, down = unit(knee - hip), unit(hip + along * d - knee)
        hinge = -np.cross(up, pole)
        set_world(leg["hip"], aim(*leg["thigh"], up, hinge))
        set_world(leg["knee"], aim(*leg["shin"], down, hinge))
        set_world(leg["ankle"], turn(LEFT, -pitch) @ leg["flat"])
        return asked

    def knee_bend(self, p, drop):
        T, R, reach = self.pose(p, drop)
        WT, _ = self.b.world(T, R)
        out = {}
        for side, leg in self.legs.items():
            u, d = unit(WT[leg["knee"]] - WT[leg["hip"]]), unit(WT[leg["ankle"]] - WT[leg["knee"]])
            out[side] = np.degrees(np.arccos(np.clip(u @ d, -1, 1)))
        return out, reach

    def settle(self):
        """Lowers the hips till the legs reach every place asked of them, with the knee bent as much at
        mid-stance as the gait says."""
        g = self.g
        phases = np.linspace(0, 1, 41)[:-1]
        mid = (g["stance"] / 2)  # the left foot's mid-stance

        def fits(drop):
            reach = max(max(self.knee_bend(p, drop)[1].values()) for p in phases)
            return reach <= g["reach"] and self.knee_bend(mid, drop)[0]["L"] >= g["knee"]
        high, low = -15.0, 30.0  # lower is always nearer fitting
        for _ in range(16):
            half = (high + low) / 2
            high, low = (high, half) if fits(half) else (half, low)
        self.drop = low

    def make(self):
        """Keys: times, and for every bone its places and turns."""
        n = int(round(self.cycle * RATE))
        times = np.arange(n + 1) / n * self.cycle
        tracks = {}
        poses = [self.pose((k % n) / n) for k in range(n + 1)]
        nodes = range(1, len(self.b.T))
        for node in nodes:
            places = np.array([pz[0][node] for pz in poses])
            turns = [to_q(pz[1][node]) for pz in poses]
            for k in range(1, len(turns)):  # the short way round from one key to the next
                if turns[k] @ turns[k - 1] < 0:
                    turns[k] = -turns[k]
            tracks[node] = (places, np.array(turns))
        return times, tracks


def original():
    return Glb(subprocess.check_output(["git", "-C", ROOT, "show", "%s:%s" % (FIRST, PATH)]))


def made(glb=None):
    body = Body(glb or original())
    return {g["name"]: Gait(body, g).make() for g in GAITS}


def put(path=os.path.join(ROOT, PATH)):
    glb = Glb(open(path, "rb").read())
    new = with_animations(glb, made())
    with open(path, "wb") as f:
        f.write(new.bytes())


def same(glb, anims):
    """glb's animations named in anims are those."""
    for a in glb.json.get("animations", []):
        if a["name"] not in anims:
            continue
        times, tracks = anims[a["name"]]
        had = glb.read(a["samplers"][0]["input"])[:, 0]
        if len(had) != len(times) or len(a["channels"]) != 2 * len(tracks) or not np.allclose(had, times.astype(np.float32)):
            return False
        for ch in a["channels"]:
            node, path = ch["target"]["node"], ch["target"]["path"]
            if node not in tracks:
                return False
            want = tracks[node][0 if path == "translation" else 1].astype(np.float32)
            got = glb.read(a["samplers"][ch["sampler"]]["output"])
            if got.shape != want.shape or not np.allclose(got, want, atol=1e-5):
                return False
    return True


if __name__ == "__main__":
    if sys.argv[1:] == ["--check"]:
        ok = same(Glb(open(os.path.join(ROOT, PATH), "rb").read()), made())
        print("the soldier's walk and run are gait.py's" if ok else "the soldier's walk and run are not gait.py's")
        sys.exit(0 if ok else 1)
    put()
    print("the soldier walks and runs as gait.py makes him")
