#!/usr/bin/env python3
"""Makes the darkling, the golem and the lifeboat, sculpted in code on the original models' own bones.

    python3 tools/model_art.py [NAME ...]    # write them, into assets/models (or OUT=folder)
    python3 tools/model_art.py --check       # the original bones and animations are all still there

tools/sculpt.py says how. Units are the original's, 0.025 m, z up, and they face -y. Afterwards import them
(godot --headless --import) and render the native builds' sprites again (native/tools/render_sprites.gd).
"""
import os
import subprocess
import sys

import numpy as np

sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
from sculpt import Bake, Glb, Low, Noise, Solid, lighten, mix, picture, soft, unit, write_glb  # noqa: E402

ROOT = os.path.dirname(os.path.dirname(os.path.abspath(__file__)))
FIRST = "9aae73a"  # the last commit with the original models
PATHS = {"darkling": "assets/models/Darkling/darkling.glb", "golem": "assets/models/Golem/golem.glb",
         "lifeboat": "assets/models/Lifeboat/lifeboat.glb"}
DRAFT = bool(os.environ.get("DRAFT"))  # small pictures, for a quick look


def original(name):
    return Glb(subprocess.check_output(["git", "-C", ROOT, "show", "%s:%s" % (FIRST, PATHS[name])]))


def folder(name):
    out = os.environ.get("OUT") or os.path.join(ROOT, os.path.dirname(PATHS[name]))
    os.makedirs(out, exist_ok=True)
    return out


def dull(bake, rough):
    """The picture of how rough each place is, as glTF keeps it: in the green."""
    rough = np.clip(rough, 0.05, 1) * 255
    return picture(bake.fill(np.stack([np.full(len(rough), 255.0), rough, np.zeros(len(rough))], -1)))


def material(name, pictures):
    """glTF's, by what each picture's name ends in."""
    at = {file.split(".")[0].split("_")[-1]: {"index": k} for k, file in enumerate(pictures)}
    out = {"name": name, "pbrMetallicRoughness": {"metallicFactor": 0.0, "roughnessFactor": 1.0, "baseColorTexture": {"index": 0},
                                                  "metallicRoughnessTexture": at["rough"]}, "normalTexture": at["normal"]}
    if "glow" in at:
        out.update(emissiveTexture=at["glow"], emissiveFactor=[1, 1, 1])
    return out


def save(name, low, joints, weights, pictures):
    """pictures: {file: image}, its colour first."""
    for file, image in pictures.items():
        if file.endswith(".jpg"):
            image.save(os.path.join(folder(name), file), quality=95 if "normal" in file else 92, subsampling=0)
        else:
            image.save(os.path.join(folder(name), file), optimize=True)
    write_glb(os.path.join(folder(name), name + ".glb"), original(name), low, joints, weights,
              material(name, pictures), list(pictures))
    print("%s: %d triangles, %d vertices" % (name, len(low.F), len(low.P)))


# The darkling: skin over bone, claws, and a skull for a face.

# its bones, as (its left, its right) where there are two
D_SPINE, D_SPINE1, D_SPINE2, D_NECK, D_HEAD, D_JAW = 3, 4, 5, 6, 7, 9
D_CLAV, D_ARM, D_FORE, D_HAND, D_FINGERS = (11, 15), (12, 16), (13, 17), (14, 18), (28, 27)
D_THIGH, D_CALF, D_FOOT, D_TOES = (19, 22), (20, 23), (21, 24), (26, 25)


def darkling_body():
    b = Solid(mirror=True)
    # the trunk: a cage of ribs over a hollow belly
    b.ball((0, 0.6, 63.2), (7.3, 5.3, 8.4), 0, D_SPINE2)
    b.ball((0, -0.6, 67.4), (8.2, 3.7, 3.2), 3, D_SPINE2)
    b.ball((0, 1.7, 54.5), (5.0, 3.7, 10), 3.0, D_SPINE1)
    b.ball((0, 2.7, 46.6), (6.2, 4.0, 4.3), 2.5, D_SPINE)
    b.limb([(1.4, -0.8, 45.6), (4.0, -0.4, 48.0), (5.9, 2.4, 49.2), (4.4, 5.0, 48.6)], [0.8, 0.9, 1.0, 0.8], 2.2, D_SPINE)
    b.limb([(0.6, -4.2, 60.0), (3.2, -3.6, 57.6), (5.8, -0.6, 56.2)], [0.7, 0.7, 0.6], 2.4, D_SPINE2)
    b.ball((4.2, -3.6, 65.4), (3.6, 1.7, 2.3), 1.4, D_SPINE2)
    b.ball((0, -5.8, 64.5), (0.9, 1.2, 4.2), 1.2, D_SPINE2, cut=True, stuff=None)
    b.ball((4.7, 4.3, 65.0), (2.5, 1.3, 4.6), 1.3, D_SPINE2, axes=[(0.95, 0.2, 0.25), (-0.2, 0.98, 0), (-0.25, 0, 0.97)])
    b.limb([(2.6, 5.1, 68.0), (8.6, 1.8, 69.2)], [0.7, 0.8], 1.0, D_SPINE2)
    b.limb([(1.1, -4.3, 68.9), (5.2, -4.4, 69.7), (10.0, -2.2, 69.0)], [0.8, 0.7, 0.8], 1.5, D_CLAV)
    # the backbone
    back = np.array([(46, 6.4), (50, 5.6), (55, 4.7), (60, 5.5), (64, 5.6), (68, 4.0), (71, 1.4), (73.5, -0.4)])
    for z in np.arange(47.5, 73.5, 2.6):
        bone = D_SPINE if z < 52 else D_SPINE1 if z < 59 else D_SPINE2 if z < 69 else D_NECK
        b.ball((0, np.interp(z, back[:, 0], back[:, 1]) + 0.25, z), (0.75, 1.15, 0.95), 0.9, bone)
    # the neck, and its cords
    b.limb([(0, -1.0, 68.8), (0, -3.0, 74.6)], [2.3, 1.9], 1.8, D_NECK)
    b.limb([(0.7, -4.4, 69.2), (2.7, -2.9, 75.4)], [0.5, 0.6], 0.7, D_NECK)
    b.limb([(0, -4.0, 70.0), (0, -6.0, 73.4)], [0.8, 1.0], 0.9, D_NECK)
    b.limb([(1.6, 0.6, 73.0), (4.4, 1.4, 70.0), (9.6, 0.0, 68.4)], [1.0, 1.3, 1.0], 2.2, D_SPINE2)
    # the arms
    b.ball((11.1, -1.0, 66.6), (2.3, 2.7, 3.0), 1.6, D_ARM)
    b.limb([(11.3, -1.2, 66.0), (16.2, -1.7, 56.2)], [1.6, 1.15], 1.2, D_ARM)
    b.limb([(12.2, -2.6, 64.4), (13.8, -3.0, 61.2), (15.6, -2.7, 57.2)], [0.9, 1.35, 0.6], 0.8, D_ARM)
    b.limb([(12.5, 0.4, 64.4), (14.4, 0.4, 60.4), (16.2, -0.4, 56.8)], [1.1, 1.2, 0.6], 0.8, D_ARM)
    b.ball((16.6, -0.5, 55.4), (1.15, 1.35, 1.4), 0.8, D_FORE)
    b.limb([(16.4, -1.9, 55.6), (18.1, -8.9, 45.8)], [1.2, 0.8], 0.9, D_FORE)
    b.limb([(16.5, -2.9, 55.0), (17.3, -5.2, 52.0), (17.9, -8.0, 47.6)], [0.9, 1.3, 0.5], 0.7, D_FORE)
    b.limb([(16.8, -0.7, 54.6), (18.2, -7.6, 46.2)], [0.75, 0.65], 0.6, D_FORE)
    # the hands: three fingers and a thumb, all claw
    wrist, knuckles = np.array((18.1, -9.2, 45.1)), np.array((17.5, -12.8, 40.4))
    along, across = unit(knuckles - wrist), np.array((0.05, -0.8, 0.6))
    b.ball(wrist + along * 0.2, (0.9, 1.3, 1.2), 0.8, D_HAND)
    for k, o in enumerate((1.9, 0.0, -1.9)):
        base = knuckles + across * o - along * (0.3 * abs(o) - 0.2)
        b.limb([wrist + across * o * 0.35, base], [0.95, 0.9], 0.7, D_HAND)
        b.ball(base + (0.35, 0, 0), 0.95, 0.5, D_FINGERS)
        way = unit(along + across * o * 0.09)
        one = base + way * (3.6 if k == 1 else 3.1) + (0.0, 0, 0)
        two = one + unit(way + np.array((-0.75, 0, 0))) * 2.7
        tip = two + unit(way + np.array((-1.7, 0, 0))) * 3.6
        b.limb([base, one, two], [0.72, 0.66, 0.52], 0.35, D_FINGERS)
        b.ball(one + (0.15, 0, 0), 0.78, 0.4, D_FINGERS)
        b.limb([two - (tip - two) * 0.12, tip], [0.6, 0.16], 0.1, D_FINGERS, "claw")
    b.limb([(17.9, -10.2, 44.2), (17.0, -13.2, 43.6), (16.0, -15.4, 42.2)], [0.95, 0.75, 0.55], 0.6, D_HAND)
    b.limb([(16.1, -15.2, 42.4), (14.6, -17.4, 39.8)], [0.6, 0.16], 0.1, D_HAND, "claw")
    # the legs
    b.ball((6.9, 3.4, 44.8), (2.2, 2.6, 3.2), 1.6, D_THIGH)
    b.limb([(5.2, 2.4, 44.0), (7.1, -2.6, 23.6)], [2.9, 1.5], 1.8, D_THIGH)
    b.limb([(5.6, -0.6, 42.6), (6.3, -2.6, 34.0), (7.1, -3.9, 25.6)], [1.5, 2.1, 0.8], 1.1, D_THIGH)
    b.limb([(7.6, 1.8, 42.0), (7.9, -0.6, 33.0), (7.9, -2.6, 25.0)], [1.4, 1.5, 0.7], 0.9, D_THIGH)
    b.limb([(5.2, 5.0, 43.6), (6.2, 2.6, 34.0), (7.3, -0.4, 24.4)], [2.0, 1.8, 0.7], 1.1, D_THIGH)
    b.ball((7.0, -4.0, 22.8), (1.45, 1.25, 1.75), 0.8, D_CALF)
    b.limb([(7.1, -3.0, 22.6), (8.8, 3.0, 7.2)], [1.45, 0.95], 0.9, D_CALF)
    b.limb([(7.4, -0.6, 21.2), (7.9, 2.0, 16.6), (8.7, 4.0, 9.0)], [1.0, 1.7, 0.5], 0.9, D_CALF)
    b.limb([(8.6, 3.9, 10.6), (8.9, 5.2, 4.0)], [0.45, 0.6], 0.5, D_FOOT)
    b.ball((8.9, 3.2, 5.9), (1.5, 1.5, 1.6), 0.8, D_FOOT)
    b.limb([(8.8, 4.2, 4.4), (8.7, 5.2, 1.5)], [1.2, 0.95], 0.9, D_FOOT)
    b.limb([(8.7, 5.6, 1.5), (8.4, 8.4, 0.1)], [0.65, 0.04], 0.15, D_FOOT, "claw")
    for ball, mid, tip in (((6.7, -4.0, 1.7), (5.5, -7.2, 2.2), (4.3, -11.0, 0.05)),
                           ((9.3, -5.0, 1.8), (9.6, -8.6, 2.4), (9.9, -13.0, 0.05)),
                           ((11.9, -3.9, 1.7), (13.4, -6.6, 2.1), (15.2, -9.8, 0.05))):
        b.limb([(8.9, 2.4, 5.2), ball], [1.25, 1.1], 0.9, D_FOOT)
        b.limb([ball, mid], [1.1, 0.95], 0.5, D_TOES)
        b.ball(np.array(mid) + (0, 0, 0.1), 1.05, 0.4, D_TOES)
        b.limb([mid, tip], [0.85, 0.05], 0.1, D_TOES, "claw")

    grain, big = Noise(5), Noise(9)

    def detail(p, _):
        x, y, z = p[..., 0], p[..., 1], p[..., 2]
        # ribs, falling as they come round to the front
        cage = soft(z, 54.5, 57.5) * soft(z, 68.5, 65.5) * soft(x, 0.9, 2.2) * soft(x, 9.6, 8.0)
        ribs = np.cos((z - 0.42 * y - 0.10 * x) * 2 * np.pi / 2.35)
        out = 0.52 * cage * soft(ribs, -0.7, 0.8)
        belly = soft(z, 57, 54) * soft(z, 47, 50) * soft(y, 1.5, -1.0)
        out = out + 0.10 * belly * np.cos((z + 0.5 * big.at(p, 3.0)) * 2 * np.pi / 1.7)
        # sinew down the limbs
        limb = np.maximum(soft(x, 11.5, 13) * soft(z, 45, 47), soft(z, 45, 40) * soft(z, 7, 10))
        strand = grain.fbm(p * np.array([1.0, 1.0, 0.16]), 1.1, 3)
        out = out + 0.22 * limb * strand
        vein = np.abs(big.fbm(p * np.array([1, 1, 0.45]), 3.4, 3))
        out = out + 0.07 * np.exp(-(vein / 0.03) ** 2) * soft(big.at(p + 50, 9), 0.0, 0.4)
        wrinkle = np.abs(grain.fbm(p * np.array([0.6, 0.6, 1.5]), 1.6, 3))
        out = out - 0.07 * np.exp(-(wrinkle / 0.05) ** 2)
        pore = grain.crack(p, 0.62, 0.5)  # leathery, close to
        return out + 0.03 * grain.fbm(p, 1.0, 2) - 0.03 * np.exp(-(pore / 0.07) ** 2)
    b.detail = detail
    return b


def darkling_head(plain=False):
    """plain: with its mouth shut and no small holes, for the light mesh, whose picture then shows them."""
    h = Solid(mirror=True)
    H, J = D_HEAD, D_JAW
    h.ball((0, -4.1, 80.6), (4.1, 5.3, 4.5), 0, H, "bone")
    h.ball((0, -7.0, 81.2), (3.5, 3.3, 3.0), 1.2, H, "bone")
    h.limb([(0, -6.8, 78.6), (0, -8.8, 76.4)], [2.7, 1.9], 1.2, H, "bone")
    h.limb([(0.9, -9.9, 79.5), (2.3, -9.7, 80.3), (4.0, -7.3, 79.9)], [0.6, 0.8, 0.6], 0.7, H, "bone")   # the brow
    h.limb([(1.7, -9.5, 77.0), (3.5, -7.8, 77.3), (4.2, -4.6, 77.9)], [0.65, 0.8, 0.5], 0.6, H, "bone")   # the cheek
    h.limb([(0, -10.0, 79.3), (0, -10.5, 78.0)], [0.6, 0.45], 0.6, H, "bone")
    h.ball((4.7, -6.3, 79.5), (1.2, 2.1, 1.7), 1.0, H, None, cut=True)                                    # the temple
    h.ball((3.6, -7.0, 75.4), (1.1, 1.7, 1.2), 0.8, H, None, cut=True)
    h.ball((1.95, -10.3, 78.6), (1.25, 2.2, 1.0), 0.45, H, "dark", cut=True,
           axes=[(0.97, 0, 0.22), (0, 1, 0), (-0.22, 0, 0.97)])                                            # the eyes
    arc = [np.array((2.5 * np.sin(t), -7.3 - 3.05 * np.cos(t), 0)) for t in np.linspace(0, 1.45, 7)]
    h.limb([a + (0, 0.45, 75.9) for a in arc], [0.75] * 7, 0.4, H, "bone")
    h.limb([a * (0.93, 1, 1) + (0, 0.45, 73.3) for a in arc], [0.8] * 7, 0.35, J, "bone")
    h.ball((0, -9.9, 73.0), (1.4, 0.9, 0.85), 0.6, J, "bone")
    h.limb([(2.3, -7.4, 73.4), (3.3, -4.6, 74.6), (3.6, -3.9, 77.4)], [0.75, 0.85, 0.6], 0.6, J, "bone")
    if plain:
        h.limb([a * (0.95, 1, 1) + (0, 0.45, 74.6) for a in arc], [0.7] * 7, 0.5, J, "bone")
        h.ball((0, -6.0, 75.4), (2.4, 3.2, 2.4), 0.5, H, "bone")
        return h
    h.ball((1.95, -8.7, 78.55), (0.75, 0.6, 0.42), 0.0, H, "eye", axes=[(0.95, 0, 0.3), (0, 1, 0), (-0.3, 0, 0.95)])
    h.limb([(0.42, -10.9, 76.6), (0.12, -10.9, 77.9)], [0.5, 0.2], 0.15, H, "dark", cut=True)              # the nose
    # the jaws, and the teeth that show between them
    h.limb([a * (0.93, 1, 1) + (0, 0.55, 74.6) for a in arc], [0.55] * 7, 0.0, J, "dark")
    for k, t in enumerate(np.linspace(0.11, 1.32, 6)):
        a = np.array((2.5 * np.sin(t), -7.3 - 3.05 * np.cos(t), 0))
        w = 0.30 - 0.02 * k
        fang = 0.45 if k == 2 else 0.0
        h.limb([a + (0, 0.1, 75.7), a * (0.99, 1, 1) + (0, 0.05, 74.75 - fang)], [w, w * (0.45 if fang else 0.8)], 0.08, H, "tooth")
        a = a * (0.93, 1, 1)
        h.limb([a + (0, 0.1, 73.5), a + (0, 0.02, 74.4)], [w, w * 0.75], 0.08, J, "tooth")

    grain = Noise(15)

    def detail(p, solid):
        crack = grain.crack(p + 3, 3.4)
        out = -0.09 * np.exp(-(crack / 0.07) ** 2) * soft(p[..., 2], 78.5, 80) * soft(grain.at(p, 4), -0.1, 0.25)
        pit = grain.fbm(p, 0.9, 3)
        return out + 0.07 * pit - 0.10 * soft(grain.fbm(p + 9, 0.7, 2), 0.35, 0.6)
    h.detail = detail
    return h


# skin, its shadows, its worn heights, bone, teeth, claws, and what it has trodden in
SKINS = ({"skin": (112, 113, 116), "deep": (40, 40, 46), "worn": (178, 177, 172), "bone": (186, 182, 170),
          "tooth": (214, 208, 188), "claw": (46, 43, 44), "dirt": (58, 52, 46), "eye": (255, 92, 60)},
         {"skin": (112, 92, 74), "deep": (42, 29, 25), "worn": (172, 148, 120), "bone": (188, 168, 132),
          "tooth": (208, 186, 112), "claw": (44, 36, 30), "dirt": (50, 40, 30), "eye": (255, 92, 60)},
         {"skin": (70, 100, 116), "deep": (20, 34, 48), "worn": (150, 180, 186), "bone": (172, 186, 184),
          "tooth": (222, 222, 208), "claw": (198, 200, 192), "dirt": (40, 50, 54), "eye": (214, 238, 255)})


def darkling():
    body, head = darkling_body(), darkling_head()
    V, Q = body.mesh((-0.8, -18.5, -0.6), (20.5, 9.5, 76), 0.3)
    HV, HQ = darkling_head(plain=True).mesh((-0.4, -11.8, 71.4), (5.2, 2.0, 86), 0.16)
    keep = [((17.4, -14, 39.5), 5.0, 0.80), ((9.5, -4, 1.5), 5.5, 0.7), ((9, 6, 1), 3, 0.7)]
    low = lighten([{"V": V, "Q": Q, "triangles": 360, "half": True, "keep": keep, "force": 2.0},
                   {"V": HV, "Q": HQ, "triangles": 140, "half": True, "sharp": 2.1}])
    low = Low(*low, half=(0, 1))
    bake = Bake(low, 256 if DRAFT else 1024)
    n = len(bake.P)
    P, N, light, out = np.zeros((n, 3)), np.zeros((n, 3)), np.zeros(n), np.zeros(n)
    stuffs = {s: np.zeros(n) for s in ("skin", "bone", "tooth", "claw", "dark", "eye")}
    for k, solid in enumerate((body, head)):
        at = bake.piece == k
        P[at], N[at], light[at], out[at], _ = bake.onto(solid, at)
        for s, w in solid.stuffs(P[at], 0.10 if k == 0 else 0.05).items():
            stuffs[s][at] = w
    big, grain = Noise(21), Noise(22)
    patch, speck = big.fbm(P, 9, 4), grain.fbm(P, 1.4, 4)
    x, y, z = P.T
    pictures = {}
    for k, c in enumerate(SKINS):
        skin = mix(c["skin"], c["deep"], 0.55 * soft(patch, 0.0, 0.5))
        skin = mix(skin, c["worn"], 0.30 * soft(-patch, 0.05, 0.5))
        skin = mix(skin, c["worn"], 0.45 * soft(-out, 0.0, 1.6) * soft(light, 0.55, 0.9))
        dirty = np.maximum(soft(z, 15, 1), soft(np.linalg.norm(P - (17.4, -14, 39.5), axis=1), 10, 3))
        skin = mix(skin, c["dirt"], 0.7 * dirty * soft(speck, -0.5, 0.3))
        bone = mix(c["bone"], c["deep"], 0.40 * soft(patch + 0.5 * speck, 0.0, 0.6))
        bone = mix(bone, c["skin"], np.minimum(0.25 + soft(z, 77.4, 73.6) * 0.4 + 0.6 * soft(y, -7.0, -1.0), 0.9))
        tooth = mix(c["tooth"], c["deep"], 0.45 * soft(speck, 0, 0.6))
        claw = mix(c["claw"], c["worn"], 0.35 * soft(speck, 0.1, 0.6))
        colour = sum(w[:, None] * a for w, a in ((stuffs["skin"], skin), (stuffs["bone"], bone), (stuffs["tooth"], tooth),
                                                (stuffs["claw"], claw), (stuffs["dark"], np.array((16.0, 12, 13))),
                                                (stuffs["eye"], np.array(c["eye"], float))))
        colour = colour * (1 + 0.07 * speck)[:, None]
        shade = soft(light, 0.05, 1.0) * 0.82 + 0.18
        shade = shade + (1 - shade) * stuffs["eye"]
        shade = shade * (1 - 0.30 * soft(out, 0.15, 1.2) * (1 - stuffs["eye"]))
        colour = colour * mix(mix(np.array(c["deep"], float) / 90, 1.0, shade), 1.0, stuffs["eye"]) * (0.25 + 0.75 * shade)[:, None]
        pictures["darkling%d.jpg" % (k + 1)] = picture(bake.fill(colour))
    glow = soft(stuffs["eye"], 0.5, 0.9)[:, None] * np.array((255, 70, 30))
    # sweat on its heights, spit on its teeth
    rough = (stuffs["skin"] * (0.58 + 0.25 * soft(out, -0.2, 0.8) + 0.14 * speck) + stuffs["bone"] * (0.55 + 0.18 * speck)
             + stuffs["tooth"] * 0.22 + stuffs["claw"] * (0.30 + 0.15 * speck) + stuffs["dark"] * 0.45 + stuffs["eye"] * 0.12)
    pictures = {"darkling1.jpg": pictures["darkling1.jpg"], "darkling_normal.jpg": picture(bake.normals(N)), "darkling_rough.jpg": dull(bake, rough),
                "darkling_glow.png": picture(bake.fill(glow)), **pictures}
    # its other half
    F = low.F
    J = np.zeros((len(low.P), 4), int)
    W = np.zeros((len(low.P), 4))
    names = len(original("darkling").rest()[0])
    for k, solid in enumerate((body, head)):
        at = low.piece == k
        J[at], W[at] = solid.weights(low.P[at] + (1e-4, 0, 0), names, 0.8 if k == 0 else 0.15)
    pair = np.arange(names)
    for a, b in (D_CLAV, D_ARM, D_FORE, D_HAND, D_FINGERS, D_THIGH, D_CALF, D_FOOT, D_TOES):
        pair[a], pair[b] = b, a
    flip = np.array((-1, 1, 1))
    low.F = np.concatenate([F, F[:, ::-1] + len(low.P)])
    low.P, low.N, low.T = (np.concatenate([a, a * flip]) for a in (low.P, low.N, low.T))
    low.uv, low.w = np.concatenate([low.uv, low.uv]), np.concatenate([low.w, -low.w])
    J, W = np.concatenate([J, pair[J]]), np.concatenate([W, W])
    files = ["darkling1.jpg", "darkling_normal.jpg", "darkling_rough.jpg", "darkling_glow.png"]
    extra = {f: p for f, p in pictures.items() if f not in files}
    for f, p in extra.items():
        p.save(os.path.join(folder("darkling"), f), quality=92, subsampling=0)
    save("darkling", low, J, W, {f: pictures[f] for f in files})


# The golem: hewn stones, one or more to a bone, that only touch. Each is made in its bone's own space, x across, y to
# the front and z up; an arm's or a leg's is the right one's, x to the inside, y to the front and z along it, and the
# left one's is that turned over.

class Rocks(Solid):
    def __init__(self, seed, mirror=False):
        super().__init__(mirror)
        self.dice = np.random.default_rng(seed)
        self.grain, self.big = Noise(seed), Noise(seed + 50)
        self.detail = self.hewn
        self.light = ([], [])

    def rock(self, at, half, k=0.6, taper=0.0, axes=None, chips=6, round=1.0, stuff="stone", cut=False):
        """A block, its corners knocked off."""
        half = np.array(half, float)
        planes = []
        for _ in range(chips):
            way = self.dice.choice([-1, 1], 3) * self.dice.uniform(0.35, 1.0, 3)
            way = unit(way / half ** 0.5)
            planes.append((way, (np.abs(way) * half).sum() * self.dice.uniform(0.76, 0.9)))
        return self.block(at, half, round, k, None, stuff, cut, axes, taper, planes)

    def box(self, at, half, axes, round, taper):
        """A block too small to be cut down to its few triangles: its light mesh is a box, open where it joins."""
        self.block(at, half, round, 0.0, None, "stone", axes=axes, taper=taper)
        h = np.array(half) - 0.12 * round
        ring = np.array([(-1, -1), (1, -1), (1, 1), (-1, 1)])
        V = [np.array((x * h[0] * g, y * h[1] * g, z * h[2])) @ np.array(axes) + at
             for z, g in ((-1, 1), (1, 1 - taper)) for x, y in ring]
        n = len(self.light[0])
        self.light[0].extend(V)
        self.light[1].extend([[n + i, n + (i + 1) % 4, n + 4 + (i + 1) % 4, n + 4 + i] for i in range(4)] + [[n + 4, n + 5, n + 6, n + 7]])

    def hewn(self, p, _):
        crack = self.big.crack(p, 14.0, 0.6)
        some = soft(self.big.at(p + 20, 12), -0.05, 0.25)
        out = -0.75 * np.exp(-(crack / (0.12 + 0.3 * some)) ** 2) * some
        rough = self.grain.fbm(p, 5.0, 4)
        chisel = np.abs(self.grain.at(p * np.array([1.0, 1.0, 0.45]), 1.7))
        return out + 0.42 * rough + 0.12 * chisel - 0.35 * soft(self.grain.fbm(p + 31, 1.9, 2), 0.42, 0.62)


def turned(way, side=(0, 1, 0)):
    """Axes, as rows: z along `way`, y by `side`."""
    z = unit(way)
    x = unit(np.cross(side, z))
    return np.array([x, np.cross(z, x), z])


def golem_stones():
    """[(name, bone (or right, left and the axis that turns the one to the other), its Rocks, box, triangles, sharp)]"""
    out = []
    # hips
    g = Rocks(1, True).rock((0, 1.5, 0), (14, 9, 7), taper=-0.1).rock((0, 9.0, -7.0), (5.0, 3.2, 7.5), taper=-0.45)
    g.ball((9, 1, -7), 8.0, 1.5, stuff="stone")
    out.append(("hips", 3, g, ((-1, -12, -17), (17, 15, 9)), 34, 1.0))
    g = Rocks(2, True).rock((0, 3, 0), (10, 8, 6.5), round=2.5)
    out.append(("waist", 4, g, ((-1, -8, -9), (13, 14, 9)), 14, 0.8))
    g = Rocks(3, True).rock((0, 2, 0), (19.5, 12, 8.5), taper=-0.22, chips=7)
    out.append(("ribs", 6, g, ((-1, -15, -11), (26, 20, 11)), 30, 0.9))
    # the breast and the great stones of the shoulders
    g = Rocks(4, True).rock((0, 2.0, -1), (27, 15.0, 10.5), chips=8, round=1.6)
    g.rock((0, -11, 8), (17, 9, 9), 2.0, chips=6)
    g.rock((40, 0, 6.5), (16, 14.5, 9.5), 1.0, axes=[(0.96, 0, -0.28), (0, 1, 0), (0.28, 0, 0.96)], chips=8, round=1.6)
    g.rock((31, 13.0, -2.0), (7, 4.5, 8), 1.2, chips=5)
    for r in (7.4, 4.6):  # a ring cut in it, and the mark within
        g._put(lambda p, r=r: np.hypot(np.hypot(p[..., 0], p[..., 2] + 0.5) - r, (p[..., 1] - 17.0) * 0.6) - 0.62, 0.3, None, "carved", True)
    g.block((0, 17.0, -0.5), (0.55, 1.1, 4.4), 0.2, 0.2, stuff="carved", cut=True)
    g.block((2.6, 17.0, 1.4), (2.8, 1.1, 0.5), 0.2, 0.2, stuff="carved", cut=True, axes=[(0.8, 0, -0.6), (0, 1, 0), (0.6, 0, 0.8)])
    out.append(("breast", 7, g, ((-1, -23, -16), (59, 22, 21)), 98, 1.0))
    # the head, a face cut in a block
    g = Rocks(5, True).rock((0, 6, 6.0), (10.4, 9.6, 11.6), taper=0.10, chips=5)
    g.rock((0, 15.4, 11.4), (9.8, 2.6, 2.1), 0.5, chips=2)
    g.rock((0, 14.8, -3.6), (8.4, 3.4, 3.4), 0.6, chips=3, taper=-0.1)
    g.rock((7.6, 13.6, 2.4), (2.6, 3.0, 2.8), 0.8, chips=2)
    g.rock((0, 16.4, 5.2), (2.0, 2.4, 4.4), 0.4, taper=0.35, chips=1, round=0.5)
    slant = [(0.97, 0, 0.24), (0, 1, 0), (-0.24, 0, 0.97)]
    g.block((4.9, 17.2, 7.2), (2.9, 4.2, 1.9), 0.4, 0.4, stuff="dark", cut=True, axes=slant)
    g.block((0, 18.6, 0.2), (6.4, 3.0, 0.75), 0.2, 0.3, stuff="dark", cut=True)
    for x in (1.6, 4.8):  # teeth, cut as the blocks of a wall are
        g.block((x, 18.6, 0.2), (0.22, 2.6, 2.0), 0.1, 0.2, stuff="dark", cut=True)
    g.ball((4.7, 14.0, 7.2), (2.2, 1.5, 1.3), 0, stuff="eye", axes=slant)
    out.append(("head", 8, g, ((-1, -6, -9), (13, 22, 20)), 84, 1.8))
    # the arm
    g = Rocks(6)
    g.ball((1, 0, 5), (9, 9, 8.5), 0, stuff="stone")
    out.append(("shoulder", (10, 15, 1), g, ((-10, -11, -5), (12, 11, 16)), 16, 0.6))
    g = Rocks(7).rock((1, 1, 23), (9.0, 9.5, 20), taper=-0.12, chips=9)
    g.block((1, 1, 33), (14, 14, 0.7), 0.2, 0.5, stuff="carved", cut=True)
    g.rock((1, 1, 23), (8.2, 8.7, 20), 0.4, taper=-0.12, chips=0)
    out.append(("upper arm", (11, 16, 1), g, ((-13, -13, 0), (15, 15, 47)), 44, 0.9))
    g = Rocks(8)
    g.ball((0, 0, 0), 7.5, 0, stuff="stone").rock((0, 0, 14.5), (9.6, 9.6, 11.5), 0.8, taper=-0.16, chips=8)
    for z in (17.5, 22.0):
        g.block((0, 0, z), (15, 15, 0.6), 0.2, 0.4, stuff="carved", cut=True)
    g.rock((0, 0, 14.5), (8.9, 8.9, 11.4), 0.3, taper=-0.16, chips=0)
    out.append(("forearm", (12, 17, 1), g, ((-14, -14, -9), (14, 14, 28)), 50, 0.9))
    # the hand: x to the outside and y to the back
    g = Rocks(9).rock((-1, 0, 11.5), (6.0, 12.0, 12.0), taper=(0.0, -0.1), chips=7, round=1.5)
    g.rock((-6.0, -11.5, 8), (4.8, 4.6, 7.5), 0.8, axes=turned((-0.55, -0.45, 0.7)), chips=3)
    g.rock((-13.0, -16.0, 16.0), (4.2, 4.0, 6.5), 0.3, axes=turned((-0.70, -0.15, 0.8)), chips=2, round=1.4)
    out.append(("hand", (13, 18, 0), g, ((-22, -25, -4), (8, 16, 27)), 58, 0.9))
    g = Rocks(10)
    for y, long in ((-8.6, 1.0), (0.2, 1.08), (8.8, 0.95)):
        g.box((-1.5, y, 4.0 * long), (4.6, 4.0, 6.4 * long), turned((-0.25, 0.012 * y, 1)), 1.2, 0.05)
        g.box((-7.4, y * 1.05, 13.8 * long), (4.2, 3.7, 6.2 * long), turned((-0.85, 0.012 * y, 0.9)), 1.5, 0.22)
    out.append(("fingers", (14, 19, 0), g, None, None, 0.8))
    # the leg
    g = Rocks(11).rock((-0.5, 1.5, 19), (8.8, 8.8, 21), taper=0.12, chips=9, round=1.6)
    out.append(("thigh", (23, 20, 1), g, ((-12, -10, -6), (11, 13, 43)), 28, 0.8))
    g = Rocks(12)
    g.ball((0, 1, 0), 8.0, 0, stuff="stone").rock((0, 4.5, 1), (6.0, 5.5, 6.5), 0.8, chips=5)
    g.rock((0, 0, 26), (8.6, 9.2, 21.5), 1.0, taper=-0.38, chips=9, round=1.6)
    g.block((0, 0, 37), (22, 22, 0.75), 0.2, 0.5, stuff="carved", cut=True)
    g.rock((0, 0, 26), (7.9, 8.5, 21.4), 0.4, taper=-0.38, chips=0)
    g.rock((0, 1.5, 47.6), (13.2, 14.0, 5.0), 0.8, chips=6, taper=-0.08)
    for x in (-8.4, 0, 8.4):
        g.rock((x, 14.5, 48.6), (3.9, 5.0, 4.0), 0.3, chips=3)
    out.append(("shin", (24, 21, 1), g, ((-17, -18, -9), (17, 22, 57)), 92, 1.0))
    return out


def golem():
    stones = golem_stones()
    names, rest = original("golem").rest()
    pieces = []
    for name, bone, g, box, triangles, sharp in stones:
        V, Q = g.light if box is None else g.without("carved").mesh(*box, 0.6 if name != "head" else 0.4)
        pieces.append({"V": V, "Q": Q, "triangles": triangles, "half": g.mirror, "sharp": sharp, "angle": 1.2})
    halves = [k for k, s in enumerate(stones) if s[2].mirror]
    low = Low(*lighten(pieces, 0.004), half=halves)
    bake = Bake(low, 384 if DRAFT else 1024)
    n = len(bake.P)
    P, N = np.zeros((n, 3)), np.zeros((n, 3))
    up, light, out, edge = (np.zeros(n) for _ in range(4))
    stuffs = {s: np.zeros(n) for s in ("stone", "carved", "dark", "eye")}
    for k, (name, bone, g, _, _, _) in enumerate(stones):
        at = bake.piece == k
        p, N[at], light[at], out[at], edge[at] = bake.onto(g, at, 4.0, 2.2)
        R, T = rest[bone if g.mirror else bone[0]]
        P[at], up[at] = p @ R.T + T + 13 * k, N[at] @ R[2]
        for s, w in g.stuffs(p, 0.25).items():
            stuffs[s][at] = w
    big, grain = Noise(71), Noise(72)
    patch, speck = big.fbm(P, 22, 4), grain.fbm(P, 2.2, 4)
    colour = mix((104, 101, 92), (78, 80, 80), soft(patch, -0.35, 0.35))
    colour = mix(colour, (120, 108, 86), 0.45 * soft(big.fbm(P + 90, 15, 3), 0.05, 0.4))
    colour = mix(colour, (164, 160, 146), 0.6 * soft(-edge, 0.25, 1.6) * soft(speck, -0.5, 0.2))
    colour = mix(colour, (30, 30, 28), 0.8 * soft(out, 0.5, 2.6))
    lichen = soft(grain.fbm(P + 40, 5.5, 3), 0.30, 0.42) * soft(up, -0.5, 0.3)
    colour = mix(colour, (142, 146, 118), 0.55 * lichen)
    moss = soft(up + 0.9 * big.fbm(P + 200, 12, 4) + 0.35 * soft(out, 0, 1.5), 0.55, 0.95)
    colour = mix(colour, mix((56, 66, 36), (90, 100, 54), soft(speck, -0.4, 0.4)), 0.9 * moss)
    colour = mix(colour, (44, 42, 38), 0.6 * stuffs["carved"])
    colour = mix(colour, (14, 12, 11), stuffs["dark"])
    colour = colour * (1 + 0.16 * speck)[:, None]
    shade = 0.25 + 0.75 * light
    colour = mix(colour * shade[:, None], (255, 150, 50), stuffs["eye"])
    glow = soft(stuffs["eye"], 0.3, 0.7)[:, None] * np.array((255, 120, 28))
    # damp in patches and in the cracks, rubbed smooth at its edges, dry under the moss
    damp = soft(big.fbm(P + 300, 18, 3) - 0.25 * up, 0.10, 0.35)
    rough = 0.88 - 0.42 * damp - 0.16 * soft(-edge, 0.25, 1.6) + 0.10 * speck
    rough = rough + (1.0 - rough) * np.maximum(moss, 0.7 * lichen)
    rough = rough + (0.25 - rough) * stuffs["eye"]
    colour = colour * (1 - 0.22 * damp * (1 - moss) * (1 - stuffs["eye"]))[:, None]
    pictures = {"golem.jpg": picture(bake.fill(colour)), "golem_normal.jpg": picture(bake.normals(N)),
                "golem_rough.jpg": dull(bake, rough),
                "golem_glow.png": picture(bake.fill(glow))}
    # each stone to its bone, with its other half, or its twin
    made = [[] for _ in range(7)]
    count = 0
    for k, (name, bone, g, _, _, _) in enumerate(stones):
        at = np.nonzero(low.piece == k)[0]
        F = low.F[low.face_piece == k]
        index = np.full(len(low.P), -1)
        index[at] = np.arange(len(at))
        F = index[F]
        right, left, axis = (bone, bone, 0) if g.mirror else bone
        for b, over in ((right, False), (left, True)):
            flip = np.ones(3)
            if over:
                flip[axis] = -1
            R, T = rest[b]
            made[0].append(low.P[at] * flip @ R.T + T)
            made[1].append(low.N[at] * flip @ R.T)
            made[2].append(low.T[at] * flip @ R.T)
            made[3].append(low.uv[at])
            made[4].append(low.w[at] * (-1 if over else 1))
            made[5].append((F[:, ::-1] if over else F) + count)
            made[6].append(np.full(len(at), b))
            count += len(at)
    low.P, low.N, low.T, low.uv, low.w, low.F, bone = (np.concatenate(m) for m in made)
    J = np.zeros((count, 4), int)
    J[:, 0] = bone
    save("golem", low, J, np.tile([1.0, 0, 0, 0], (count, 1)), pictures)


# The lifeboat: a clinker-built boat, its bow to +x, on its keel.

STERN, BOW = -83.6, 117.8


def hull(u):
    """At u (0 the stern, 1 the bow): x, the half breadth and height of the rail, and the keel's height."""
    x = STERN + (BOW - STERN) * u
    wide = 48.4 * np.clip(1 - np.abs((u - 0.42) / 0.58) ** 2.3, 0, 1) ** 0.72
    wide = np.where(u < 0.42, 48.4 * (1 - 0.42 * ((0.42 - u) / 0.42) ** 2.0), wide)
    return x, wide, 33.0 + 12.4 * (np.abs(u - 0.38) / 0.62) ** 2.2, 2.2 + 13.0 * soft(u, 0.78, 1.0) ** 1.6 + 3.0 * soft(u, 0.2, 0.0)


def side(u, v, inset=0.0):
    """The hull's skin: v from the keel (0) to the rail (1)."""
    x, wide, top, keel = hull(u)
    full = 1.55 - 0.75 * soft(u, 0.55, 1.0)  # round amidships, sharp at the bow
    y = np.maximum(wide - inset, 0) * np.sin(np.clip(v, 0, 1) * np.pi / 2) ** (1 / full)
    return np.stack([x - inset * 1.2 * soft(u, 0.75, 1), y, keel + inset + (top - keel - inset) * v ** 1.45], -1)


def lifeboat():
    size = 512 if DRAFT else 1024
    V, F, uv, piece, sheets = [], [], [], [], []

    def sheet(points, rect, kind, faces):
        """A grid of points (rows, columns), its part of the picture (x, y, w, h), what it is made of, and the way it
        faces: a direction, or 1 out from the middle of the boat, -1 in to it."""
        P = np.array(points, float)
        n, m, _ = P.shape
        base = sum(len(v) for v in V)
        V.append(P.reshape(-1, 3))
        x, y, w, h = rect
        # columns by how far along they are, so that the grain is not stretched
        along = np.concatenate([[0], np.cumsum(np.linalg.norm(np.diff(P, axis=1), axis=-1).mean(0))])
        down = np.concatenate([[0], np.cumsum(np.linalg.norm(np.diff(P, axis=0), axis=-1).mean(1))])
        at = np.stack(np.meshgrid(x + 3 + (w - 6) * along / along[-1], y + 3 + (h - 6) * down / down[-1]), -1).reshape(-1, 2) / 1024
        for i in range(n - 1):
            for j in range(m - 1):
                a, b, c, d = i * m + j, i * m + j + 1, (i + 1) * m + j + 1, (i + 1) * m + j
                for t in ((a, b, c), (a, c, d)):
                    q = V[-1][list(t)]
                    normal = np.cross(q[1] - q[0], q[2] - q[0])
                    if np.linalg.norm(normal) < 1e-4:
                        continue
                    way = faces if np.ndim(faces) else faces * ((q.mean(0) - (10, 0, 40)) * (0.3, 1, 1))
                    t = t if normal @ way > 0 else t[::-1]
                    F.append([base + k for k in t])
                    uv.append(at[list(t)])
                    piece.append(len(sheets))
        sheets.append((rect, along[-1], down[-1], kind))
    u = np.array([0, 0.13, 0.28, 0.44, 0.6, 0.74, 0.86, 0.95, 1.0])
    v = np.array([1.0, 0.82, 0.62, 0.40, 0.18, 0.0])
    deep = np.array([1.0, 0.72, 0.42, 0.17, 0.0])
    sheet([side(u, a) for a in v], (0, 0, 1024, 330), "outside", 1)
    lining = np.array([side(np.minimum(u, 0.985), a, 2.6) for a in deep])
    lining[:, -1, 1] = 0  # closed at the bow
    sheet(lining, (0, 330, 1024, 250), "inside", -1)
    # the rail: its top, and the band outside under it
    x, wide, top, _ = hull(u)
    out = np.stack([x + 1.2 * (u > 0.99), wide + 1.5 * (u < 0.99), top + 0.9], -1)
    inner = side(np.minimum(u, 0.985), 1.0, 3.4) + (0, 0, 0.9)
    inner[-1, 1] = 0
    sheet([out, inner], (0, 580, 1024, 26), "rail", (0, 0, 1))
    sheet([out, out - (0, 0, 3.4)], (0, 606, 1024, 26), "rail", (0.2, 1, 0))
    # the boards of the floor
    f = np.linspace(0.05, 0.86, 7)
    fx, fw, _, fk = hull(f)
    fw = np.minimum(fw * 0.52, 23.0) * (1 - 0.72 * soft(f, 0.6, 0.86))
    fz = np.maximum(9.0, fk + 5.5)
    sheet([np.stack([fx, fw, fz], -1), np.stack([fx, fw * 0, fz], -1)], (0, 632, 1024, 120), "floor", (0, 0, 1))
    # the transom that closes the stern
    t = np.array([1.0, 0.8, 0.55, 0.28, 0.0])
    edge = side(np.zeros(5), t)
    sheet([edge, edge * (1, 0, 1)], (0, 752, 200, 200), "transom", (-1, 0, 0))
    edge = side(np.full(5, 0.012), t, 2.6)
    sheet([edge, edge * (1, 0, 1)], (200, 752, 200, 200), "transom", (1, 0, 0))
    # three benches
    for k, (at, z, broad) in enumerate(((0.16, 24.5, 9), (0.44, 24.5, 8), (0.70, 26.0, 7))):
        bx = hull(at)[0]
        reach = [np.interp(z, side(np.full(40, a), np.linspace(0, 1, 40), 2.6)[:, 2],
                           side(np.full(40, a), np.linspace(0, 1, 40), 2.6)[:, 1]) for a in (at - 0.02, at + 0.05)]
        a, b = bx, bx + broad * 1.6
        ends = [[(a, reach[0], z), (a, 0, z)], [(b, reach[1], z), (b, 0, z)]]
        low_ = [[(p[0], p[1], p[2] - 2.6) for p in e] for e in ends]
        sheet(ends[::-1], (400, 752, 330, 90), "bench", (0, 0, 1))
        sheet([ends[0], low_[0]], (400, 842, 330, 24), "edge", (-1, 0, 0))
        sheet([ends[1], low_[1]], (400, 842, 330, 24), "edge", (1, 0, 0))
        sheet([low_[1], low_[0]], (400, 866, 330, 60), "edge", (0, 0, -1))
    # the keel and the stem
    ku = np.array([0.0, 0.44, 0.74, 0.86, 0.95, 1.0])
    kx, _, _, kz = hull(ku)
    stem = np.stack([np.append(kx, BOW), np.zeros(7), np.append(kz + 0.8, 45.4)], -1)
    stem[5] = (BOW - 1.0, 0, kz[-1] + 2)
    foot = stem + np.array([(0, 0, -2.8)] * 4 + [(0.8, 0, -2.8), (2.6, 0, -1.2), (2.8, 0, 1.6)])
    foot[0, 2] = -0.6
    foot[:4, 2] = np.maximum(foot[:4, 2], -0.6)
    broad = np.array([0, 1.5, 0])
    sheet([stem + broad, foot + broad], (0, 952, 1024, 40), "keel", (0, 1, 0))
    sheet([foot + broad, foot], (0, 992, 1024, 24), "keel", (0.3, 0, -1))
    V, F, uv, piece = np.concatenate(V), np.array(F), np.array(uv), np.array(piece)
    # both halves share the picture; a seam down the middle only where a sheet ends there
    low = Low(V, F, uv, piece, half=range(len(sheets)), crease=50)
    bake = Bake(low, size)
    n = len(bake.P)
    s, t = np.zeros(n), np.zeros(n)
    ys, xs = np.nonzero(bake.on)
    long, deep_ = np.zeros(n), np.zeros(n)
    for k, (rect, along, down, _) in enumerate(sheets):
        at = bake.piece == k
        x, y, w, h = rect
        s[at] = ((xs[at] + 0.5) * 1024 / size - x - 3) / (w - 6)
        t[at] = ((ys[at] + 0.5) * 1024 / size - y - 3) / (h - 6)
        long[at], deep_[at] = along, down
    kinds = np.array([sh[3] for sh in sheets])[bake.piece]
    grain, big = Noise(31), Noise(32)

    def wood(s, t):
        """How far the wood stands out, by where on its sheet a place is; with how dark a seam is there, which board it
        is, and where nails are."""
        a, b = s * long, t * deep_
        out, seam, board, nail = np.zeros(n), np.zeros(n), np.zeros(n), np.zeros(n)
        for kind, boards, lap in (("outside", 6, 1.0), ("inside", 5, 0.0), ("floor", 4, 0.0), ("transom", 5, 0.0),
                                  ("bench", 2, 0.0), ("rail", 1, 0), ("edge", 1, 0), ("keel", 1, 0)):
            on = kinds == kind
            q = (t if kind != "transom" else np.clip((44 - bake.P[:, 2]) / 40, 0, 0.999)) * boards
            q = q + 0.03 * big.at(np.stack([a / 9, q * 3, q * 0], -1), 1.0) if boards > 1 else q
            c = np.clip(np.floor(q), 0, boards - 1)
            f = q - c
            if lap:  # each strake's lower edge lies over the next one's top
                rise = 0.95 * f - 1.0 * soft(f, 0.955, 1.0)
                line = np.exp(-(f / 0.05) ** 2)
                nails = np.hypot(((a + 3) % 7.0) - 3.5, (f - 0.88) * deep_ / boards)
            else:
                edge = np.minimum(f, 1 - f) * deep_ / boards
                rise = -0.55 * np.exp(-(edge / 0.32) ** 2) * (boards > 1)
                line = np.exp(-(edge / 0.4) ** 2) * (boards > 1)
                nails = np.full(n, 9.0)
            butt = np.abs(((a + 47.0 * c + 13 * (c % 2)) % 92.0) - 46.0) if kind in ("outside", "floor", "inside") else np.full(n, 9.0)
            rise = rise - 0.4 * np.exp(-(butt / 0.25) ** 2)
            line = np.maximum(line, 0.8 * np.exp(-(butt / 0.35) ** 2))
            if kind == "inside":  # ribs across it
                rib = np.abs(((a + 4) % 17.0) - 8.5)
                over = soft(rib, 2.0, 1.5)
                rise, line = rise * (1 - over) + 1.7 * over, line * (1 - over) + 0.75 * np.exp(-((rib - 2.2) / 0.5) ** 2)
                c = np.where(over > 0.5, 20 + np.floor((a + 4) / 17), c)
            if kind in ("floor", "bench"):
                nails = np.hypot(((a + 4) % (26.0 if kind == "floor" else 90.0)) - 4, (np.abs(f - 0.5) - 0.28) * deep_ / boards)
            out[on], seam[on], board[on], nail[on] = rise[on], line[on], (c + 31 * bake.piece)[on], nails[on]
        fibre = grain.fbm(np.stack([a / 11, b * 1.0 + board * 7.7, board * 3.1], -1), 1.0, 4)
        split = np.exp(-(grain.fbm(np.stack([a / 26, b * 0.8 + board * 5.1, board], -1), 1.0, 3) / 0.035) ** 2)
        out = out + 0.16 * fibre - 0.30 * split * soft(big.at(np.stack([a, b, board * 9], -1), 14), 0.1, 0.5)
        return out - 0.25 * np.exp(-(nail / 0.45) ** 2), seam, board, nail, fibre, split

    e = 0.10
    rise, seam, board, nail, fibre, split = wood(s, t)
    dx = (wood(s + e / long, t)[0] - wood(s - e / long, t)[0]) / (2 * e)
    dy = (wood(s, t + e / deep_)[0] - wood(s, t - e / deep_)[0]) / (2 * e)
    # the picture's x and y ways, out on the boat
    local = unit(np.stack([-dx, dy, np.ones(n)], -1))
    normal = bake.fill(local * 127.5 + 127.5, 128.0)
    P = bake.P
    worn = big.fbm(P + 40, 26, 4)
    tone = np.random.default_rng(4).uniform(-1, 1, 4000)[(board.astype(int) * 37) % 4000]
    colour = mix((150, 122, 88), (120, 94, 66), 0.5 + 0.5 * tone)
    colour = mix(colour, (150, 144, 130), 0.55 * soft(worn, -0.3, 0.35))            # greyed by the weather
    colour = colour * (1 + 0.30 * fibre)[:, None]
    # what is left of its paint: white, with a red strake at the top
    skin = np.isin(kinds, ("outside", "transom")) & (bake.piece != 6)  # 6: the transom from inside
    strake = np.where(kinds == "outside", np.floor(t * 6), 9)
    paint = mix((206, 200, 184), (134, 50, 40), (strake == 0) * 1.0)
    paint = np.where((kinds == "rail")[:, None], np.array((134, 50, 40.0)), paint)
    left = soft(big.fbm(P + 7, 13, 4) + 0.35 * grain.fbm(P, 2.2, 3) + 0.25 * fibre - 0.5 * seam, -0.28, -0.12)
    left = left * (skin | (kinds == "rail")) * soft(P[:, 2], 8, 14) * (1 - 0.8 * split)
    colour = mix(colour, paint * (1 + 0.10 * fibre)[:, None], 0.92 * left)
    colour = mix(colour, (62, 66, 44), 0.65 * soft(P[:, 2] + 5 * worn, 13, 4) * np.isin(kinds, ("outside", "keel", "transom")))
    colour = mix(colour, (30, 22, 16), 0.78 * seam)
    colour = mix(colour, (30, 22, 16), 0.5 * split * soft(big.at(P, 14), 0.1, 0.5) * (1 - left))
    colour = mix(colour, (74, 44, 28), 0.85 * np.exp(-(nail / 0.55) ** 2))
    colour = mix(colour, (86, 58, 40), 0.30 * np.exp(-(nail / 1.5) ** 2))
    shade = np.ones(n)
    inside = np.isin(kinds, ("inside",)) | (bake.piece == 6)
    shade = np.where(inside, 0.52 + 0.48 * soft(P[:, 2], 8, 36), shade)
    shade = np.where(kinds == "floor", 0.62 + 0.18 * soft(t, 0, 0.5), shade)
    shade = np.where(kinds == "edge", 0.6, shade)
    shade = np.where(np.isin(kinds, ("outside", "keel")), 0.55 + 0.45 * soft(P[:, 2], 0, 18), shade)
    colour = colour * shade[:, None]
    # paint keeps some gloss, wet wood by the water more
    wet = soft(P[:, 2] + 4 * worn, 12, 5) * np.isin(kinds, ("outside", "keel", "transom", "inside"))
    rough = 0.86 + 0.10 * fibre - 0.38 * left * (1 - 0.5 * soft(worn, -0.2, 0.3))
    rough = rough + (0.30 - rough) * 0.8 * wet
    rough = rough + (1 - rough) * seam
    flip = np.array((1, -1, 1))
    F = low.F
    low.F = np.concatenate([F, F[:, ::-1] + len(low.P)])
    low.P, low.N, low.T = (np.concatenate([a, a * flip]) for a in (low.P, low.N, low.T))
    low.uv, low.w = np.concatenate([low.uv, low.uv]), np.concatenate([low.w, -low.w])
    J = np.zeros((len(low.P), 4), int)
    save("lifeboat", low, J, np.tile([1.0, 0, 0, 0], (len(J), 1)),
         {"lifeboat.jpg": picture(bake.fill(colour)), "lifeboat_normal.jpg": picture(normal), "lifeboat_rough.jpg": dull(bake, rough)})


MAKERS = {"darkling": darkling, "golem": golem, "lifeboat": lifeboat}


def check():
    bad = 0
    for name, path in PATHS.items():
        was, now = original(name), Glb(open(os.path.join(ROOT, path), "rb").read())
        same = was.json["nodes"] == now.json["nodes"] and len(was.json.get("animations", [])) == len(now.json.get("animations", []))
        same = same and was.json["skins"][0]["joints"] == now.json["skins"][0]["joints"] and np.array_equal(
            was.read(was.json["skins"][0]["inverseBindMatrices"]), now.read(now.json["skins"][0]["inverseBindMatrices"]))
        for a, b in zip(was.json.get("animations", []), now.json.get("animations", [])):
            same = same and a["name"] == b["name"] and a["channels"] == b["channels"] and all(
                np.array_equal(was.read(s[k]), now.read(t[k])) for s, t in zip(a["samplers"], b["samplers"]) for k in ("input", "output"))
        if not same:
            print(name, "has other bones or animations than the original")
            bad = 1
    if not bad:
        print("the bones and animations are the original models'")
    return bad


if __name__ == "__main__":
    if sys.argv[1:] == ["--check"]:
        sys.exit(check())
    for name in sys.argv[1:] or MAKERS:
        MAKERS[name]()
