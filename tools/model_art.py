#!/usr/bin/env python3
"""Makes the darkling, the frog, the golem, the soldiers, the lifeboat and the golem's rock, sculpted in code on the original models' own bones.

    python3 tools/model_art.py [NAME ...]    # write them, into assets/models (or OUT=folder)
    python3 tools/model_art.py --check       # the original bones and animations are all still there

The soldier's walk and run are the one exception: tools/gait.py makes them, and save() puts them in.

tools/sculpt.py says how. Units are the original's, 0.025 m, z up, and they face -y. Afterwards import them
(godot --headless --import) and render the native builds' sprites again (native/tools/render_sprites.gd).
"""
import os
import subprocess
import sys

import numpy as np

sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
from sculpt import Bake, Glb, Low, Noise, Solid, lighten, mix, picture, soft, unit, write_glb  # noqa: E402
import gait  # noqa: E402

ROOT = os.path.dirname(os.path.dirname(os.path.abspath(__file__)))
FIRST = "9aae73a"  # the last commit with the original models
PATHS = {"darkling": "assets/models/Darkling/darkling.glb", "golem": "assets/models/Golem/golem.glb",
         "frog": "assets/models/Frog/frog.glb", "lifeboat": "assets/models/Lifeboat/lifeboat.glb",
         "soldier": "assets/models/Soldier/soldier.glb", "rocka": "assets/models/Rocks/rocka.glb"}
DRAFT = bool(os.environ.get("DRAFT"))  # small pictures, for a quick look


def original(name):
    return Glb(subprocess.check_output(["git", "-C", ROOT, "show", "%s:%s" % (FIRST, PATHS[name])]))


def folder(name):
    out = os.environ.get("OUT") or os.path.join(ROOT, os.path.dirname(PATHS[name]))
    os.makedirs(out, exist_ok=True)
    return out


def dull(bake, rough, metal=None):
    """The picture of how rough each place is, and how much a metal, as glTF keeps them: in the green and the blue."""
    rough = np.clip(rough, 0.05, 1) * 255
    metal = np.zeros(len(rough)) if metal is None else np.clip(metal, 0, 1) * 255
    return picture(bake.fill(np.stack([np.full(len(rough), 255.0), rough, metal], -1)))


def material(name, pictures, metal=0.0):
    """glTF's, by what each picture's name ends in."""
    at = {file.split(".")[0].split("_")[-1]: {"index": k} for k, file in enumerate(pictures)}
    out = {"name": name, "pbrMetallicRoughness": {"metallicFactor": metal, "roughnessFactor": 1.0, "baseColorTexture": {"index": 0},
                                                  "metallicRoughnessTexture": at["rough"]}, "normalTexture": at["normal"]}
    if "glow" in at:
        out.update(emissiveTexture=at["glow"], emissiveFactor=[1, 1, 1])
    return out


def save(name, low, joints, weights, pictures, metal=0.0, shapes=None):
    """pictures: {file: image}, its colour first. shapes: write_glb's."""
    for file, image in pictures.items():
        if file.endswith(".jpg"):
            image.save(os.path.join(folder(name), file), quality=95 if "normal" in file else 92, subsampling=0)
        else:
            image.save(os.path.join(folder(name), file), optimize=True)
    write_glb(os.path.join(folder(name), name + ".glb"), original(name), low, joints, weights,
              material(name, pictures, metal), list(pictures), shapes)
    if name == "soldier":
        gait.put(os.path.join(folder(name), name + ".glb"))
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
    low = lighten([{"V": V, "Q": Q, "triangles": 900, "half": True, "keep": keep, "force": 2.0},
                   {"V": HV, "Q": HQ, "triangles": 320, "half": True, "sharp": 2.1}])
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


# The rock the golem throws: a boulder broken from a cliff, weathered, with one fresh face where it split off.

class Boulder(Rocks):
    def __init__(self, seed):
        super().__init__(seed)
        self.pits = Noise(seed + 90)
        self.breaks = []  # (way, how far from the middle): the faces where it split off
        self.detail = self.weathered

    def weathered(self, p, _):
        """A lumpy, grainy skin and some pits: worn, not worked as the golem's stones are.
        Where it split off it is fresh: flatter, only grainy."""
        lump = self.big.fbm(p + 7, 7.0, 3)
        grain = self.grain.fbm(p, 1.6, 4)
        pit = soft(self.pits.fbm(p, 2.4, 2), 0.42, 0.58)
        old = np.ones(p.shape[:-1])
        for way, far in self.breaks:
            old = np.minimum(old, soft(np.abs(p @ way - far), 0.4, 2.5))
        return (0.8 * lump - 0.5 * pit) * (0.15 + 0.85 * old) + 0.3 * grain


def boulder():
    g = Boulder(31)
    # a block split along its bedding: big facets at all angles, cut deeper than the golem's chips
    half = np.array((22.0, 19.5, 17.0))
    planes = []
    for _ in range(14):
        way = unit(g.dice.normal(size=3) / half ** 0.5)
        planes.append((way, (np.abs(way) * half).sum() * g.dice.uniform(0.6, 0.8)))
    g.block((0, 0, 0), half, 3.5, 0.0, None, "stone", taper=0.15, chips=planes)
    g.rock((-6, 7, 4), (15, 12, 12), 4.0, axes=turned((-0.3, 0.4, 0.85)), chips=9, round=5.0)
    g.rock((7, -6, -5), (14, 12, 11), 4.0, axes=turned((0.4, -0.2, 0.9)), chips=8, round=4.5)
    # where it split off: two flat, fresh faces
    for way, far, k in (((1, 0.35, 0.1), 14.5, 1.2), ((0.75, -0.3, -0.6), 15.5, 0.9)):
        g.block(unit(way) * (far + 10), (40, 40, 10), 0.5, k, stuff="broken", cut=True, axes=turned(way))
        g.breaks.append((unit(way), far))
    return g


def rocka():
    g = boulder()
    V, Q = g.mesh((-30, -30, -30), (30, 30, 30), 0.5)
    low = Low(*lighten([{"V": V, "Q": Q, "triangles": 360, "sharp": 1.0, "angle": 1.2}]))
    bake = Bake(low, 256 if DRAFT else 512)
    P, N, light, out, edge = bake.onto(g, np.ones(len(bake.P), bool), 4.0, 2.2)
    broken = g.stuffs(P, 0.3).get("broken", np.zeros(len(P)))
    up = N[:, 2]
    big, grain = Noise(81), Noise(82)
    patch, speck = big.fbm(P, 18, 4), grain.fbm(P, 1.8, 4)
    # weathered: the golem's grey, warmer in patches, rust where water ran
    colour = mix((100, 97, 88), (76, 78, 78), soft(patch, -0.35, 0.35))
    colour = mix(colour, (124, 106, 80), 0.5 * soft(big.fbm(P + 90, 12, 3), 0.05, 0.4))
    colour = mix(colour, (112, 78, 50), 0.35 * soft(big.fbm(P + 150, 6, 3), 0.25, 0.5) * (1 - broken))
    # fresh where it split: paler, cleaner, glittering a little
    fresh = mix((146, 142, 132), (120, 118, 112), soft(grain.fbm(P + 60, 3.0, 3), -0.3, 0.3))
    colour = mix(colour, fresh, broken)
    colour = mix(colour, (170, 166, 152), 0.5 * soft(-edge, 0.3, 1.8) * soft(speck, -0.5, 0.2))
    colour = mix(colour, (28, 27, 25), 0.8 * soft(out, 0.5, 2.6) * (1 - 0.7 * broken))
    lichen = soft(grain.fbm(P + 40, 2.6, 3), 0.38, 0.48) * soft(up, -0.4, 0.3) * (1 - broken)
    colour = mix(colour, mix((150, 150, 120), (176, 164, 98), soft(speck, -0.3, 0.5)), 0.6 * lichen)
    moss = soft(up + 0.9 * big.fbm(P + 200, 10, 4) + 0.35 * soft(out, 0, 1.5), 0.75, 1.1) * (1 - broken)
    colour = mix(colour, mix((52, 62, 32), (86, 96, 50), soft(speck, -0.4, 0.4)), 0.85 * moss)
    colour = colour * (1 + 0.18 * speck)[:, None]
    colour = colour * (0.3 + 0.7 * light)[:, None]
    rough = 0.9 - 0.2 * soft(-edge, 0.3, 1.8) + 0.08 * speck - 0.12 * broken
    rough = rough + (1.0 - rough) * np.maximum(moss, 0.7 * lichen)
    pictures = {"rocka.jpg": picture(bake.fill(colour)), "rocka_normal.jpg": picture(bake.normals(N)),
                "rocka_rough.jpg": dull(bake, rough)}
    # as big as the original, in its units (0.01 m: golem_look.gd scales it so), about its middle
    was = original("rocka").read(0)
    lo, hi = low.P.min(0), low.P.max(0)
    low.P = (low.P - (lo + hi) / 2) * ((was.max(0) - was.min(0)).max() / (hi - lo).max()) + (was.max(0) + was.min(0)) / 2
    n = len(low.P)
    save("rocka", low, np.zeros((n, 4), int), np.tile([1.0, 0, 0, 0], (n, 1)), pictures)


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
    lining = np.array([side(np.clip(u, 0.012, 0.985), a, 2.6) for a in deep])
    lining[:, -1, 1] = 0  # closed at the bow
    sheet(lining, (0, 330, 1024, 250), "inside", -1)
    # the rail: its top, and the band outside under it
    x, wide, top, _ = hull(u)
    out = np.stack([x + 1.2 * (u > 0.99), wide + 1.5 * (u < 0.99), top + 0.9], -1)
    inner = side(np.minimum(u, 0.985), 1.0, 3.4) + (0, 0, 0.9)
    inner[-1, 1] = 0
    out[0, 0] = inner[0, 0] = STERN - 0.8  # past the transom, not in its plane
    sheet([out, inner], (0, 580, 1024, 26), "rail", (0, 0, 1))
    sheet([out, out - (0, 0, 3.4)], (0, 606, 1024, 26), "rail", (0.2, 1, 0))
    # the boards of the floor
    f = np.linspace(0.05, 0.86, 7)
    fx, fw, _, fk = hull(f)
    fw = np.minimum(fw * 0.52, 23.0) * (1 - 0.72 * soft(f, 0.6, 0.86))
    fz = np.maximum(9.0, fk + 5.5)
    sheet([np.stack([fx, fw, fz], -1), np.stack([fx, fw * 0, fz], -1)], (0, 632, 1024, 120), "floor", (0, 0, 1))
    # the transom that closes the stern
    # (its corners are the planks' own, or slits open between them)
    edge = after = side(np.zeros(len(v)), v)
    sheet([edge, edge * (1, 0, 1)], (0, 752, 200, 200), "transom", (-1, 0, 0))
    edge = lining[:, 0]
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
    stem[0, 0] = foot[0, 0] = STERN - 0.5
    foot[:4, 2] = np.maximum(foot[:4, 2], -0.6)
    broad = np.array([0, 1.5, 0])
    sheet([stem + broad, foot + broad], (0, 952, 1024, 40), "keel", (0, 1, 0))
    sheet([foot + broad, foot], (0, 992, 1024, 24), "keel", (0.3, 0, -1))
    # what closes it all: the rail's underside, its side to the middle and its end, the transom's top, and the keel's ends
    under = np.array((0, 0, 3.4))
    sheet([out - under, inner - under], (0, 580, 1024, 26), "rail", (0, 0, -1))
    sheet([inner, inner - under], (0, 606, 1024, 26), "rail", (0, -1, 0))
    sheet([[out[0], inner[0]], [out[0] - under, inner[0] - under]], (740, 752, 60, 40), "rail", (-1, 0, 0))
    sheet([[q, q * (1, 0, 1)] for q in (after[0], lining[0, 0])], (740, 800, 280, 26), "rail", (0, 0, 1))
    for k, way in ((0, (-1, 0, 0)), (-1, (0, 0, 1))):
        sheet([[q[k] + broad, q[k]] for q in (stem, foot)], (740, 840 + 40 * (k < 0), 30, 30), "keel", way)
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


# The soldiers: Bob, Fred and Jeff are one man in three outfits, plate over cloth or mail, in a helm with a slot for his face.

# his bones, as (his left, his right) where there are two
S_SPINE, S_SPINE1, S_SPINE2, S_SPINE3, S_NECK, S_HEAD, S_JAW = 3, 4, 5, 6, 7, 8, 11
S_CLAV, S_ARM, S_FORE, S_HAND, S_FINGERS = (13, 17), (14, 18), (15, 19), (16, 20), (30, 29)
S_THIGH, S_CALF, S_FOOT, S_EYE = (21, 24), (22, 25), (23, 26), (28, 27)
EYE = np.array((1.955, -3.003, 90.755))  # where its bone turns it, so that it turns in its place
EYE_SIZE, LID_SIZE = 0.64, 0.73  # how far the ball, and the lids round it, reach from there
EYE_ACROSS, EYE_ROWS = 14, 7  # an eye's faces across, and its rings of corners: with fewer its iris is a box


def front(solid, x, z, y=-20.0, to=4.0):
    """The place where a line in from the front (or, y > to, the back) at x and z meets a solid."""
    for _ in range(60):
        d = float(solid.far(np.array([[x, y, z]]))[0])
        if d < 1e-3 or (y - to) * (-20.0 - to) < 0 and abs(y) < 0.01:
            break
        y += np.sign(to - y) * d * 0.9
    return np.array((x, y, z))


def nearest(p, points):
    from scipy.spatial import cKDTree
    return cKDTree(points).query(p)[0] if len(points) else np.full(len(p), 9.0)


def spaced(points, gap):
    """Some of the points, no two nearer than gap."""
    out = np.empty((0, 3))
    for p in points:
        if not len(out) or np.linalg.norm(out - p, axis=1).min() > gap:
            out = np.concatenate([out, p[None]])
    return out


class Boot:
    """The soles of the soldiers' boots, under his right foot (x > 0), as their own shape: the upper sits on them."""
    HEEL, TOE = 4.35, -6.4  # where the footprint's back and front circles sit, along y
    WELT = 0.35  # how far the sole stands out round the upper

    @staticmethod
    def footprint(x, y):
        """How far a place is outside the footprint of the upper, seen from under it."""
        pts = np.array([(5.45, Boot.HEEL), (6.15, -2.3), (6.65, Boot.TOE + 0.9)])
        radii = np.array([2.2, 2.6, 2.05])
        d = np.full(np.shape(x), 1e3)
        for (a, b), (ra, rb) in zip(zip(pts, pts[1:]), zip(radii, radii[1:])):
            ab = b - a
            t = np.clip(((x - a[0]) * ab[0] + (y - a[1]) * ab[1]) / (ab @ ab), 0, 1)
            d = np.minimum(d, np.hypot(x - a[0] - t * ab[0], y - a[1] - t * ab[1]) - (ra + (rb - ra) * t))
        # a toe squarer than a circle: cut a little off its end
        return np.maximum(d, (Boot.TOE - 0.95) - y)

    @staticmethod
    def top(y):
        """How high the sole comes: a block heel at the back, a thin sole under the ball."""
        return 1.2 + 1.0 * soft(y, 1.9, 2.5)

    @staticmethod
    def bottom(y):
        """Its underside: on the ground at the heel and the ball, up off it under the arch and at the toe."""
        arch = soft(y, -1.2, 0.2) * soft(y, 2.55, 2.35)
        return 0.1 + 0.5 * arch + 0.45 * soft(y, Boot.TOE + 0.9, Boot.TOE - 1.4)

    @staticmethod
    def upper(p, r=1.05):
        """The boot over the foot: straight up from the sole at its sides and toe, its top rounded over, low at the
        toe and rising to the instep."""
        x, y, z = p[..., 0], p[..., 1], p[..., 2]
        high = 2.55 + 2.7 * soft(y, Boot.TOE - 0.5, 1.0) - 0.25 * soft(y, Boot.TOE + 1.5, Boot.TOE - 1.2)
        return Boot._round(np.stack([Boot.footprint(x, y) + r, z - high + r], -1), r)

    @staticmethod
    def _round(e, r):
        """A rounded box's distance, from how far out a place is of its sides (e[..., 0]) and its top (e[..., 1])."""
        return np.linalg.norm(np.maximum(e, 0), axis=-1) + np.minimum(e.max(-1), 0) - r

    @staticmethod
    def sole(p, r=0.22):
        x, y, z = p[..., 0], p[..., 1], p[..., 2]
        return Boot._round(np.stack([Boot.footprint(x, y) - Boot.WELT + r, np.maximum(Boot.bottom(y) - z, z - Boot.top(y)) + r], -1), r)


BOOT = Boot()


class Man(Solid):
    """His body: what he wears on it, and the plates, whose edges (`edge`) rivets and rims follow."""

    def __init__(self, plain=False):
        """plain: without what is only a finger thick, for the light mesh."""
        super().__init__(mirror=True)
        self.plates, self.rivets, self.mail = [], np.empty((0, 3)), False
        self.cloth, self.big = Noise(31), Noise(32)
        self.detail = self.worked
        trunk, leg, shin = Solid(True), Solid(True), Solid(True)
        for s in (self, trunk):
            s.ball((0, 1.5, 51.2), (7.9, 6.0, 6.8), 0, S_SPINE, "trousers")
            s.ball((3.5, 4.5, 49.2), (4.2, 3.7, 5.0), 2.0, S_SPINE, "trousers")
            s.ball((0, 0.7, 59.5), (7.0, 5.6, 9.0), 1.5, S_SPINE1, "shirt")
            s.ball((0, 0.9, 67.0), (8.8, 6.0, 9.0), 2.0, S_SPINE2, "shirt")
            s.ball((0, 1.0, 73.5), (9.7, 6.4, 8.0), 2.0, S_SPINE3, "shirt")
            s.limb([(0, 1.9, 78.9), (7.6, 1.8, 79.2)], [3.0, 2.7], 2.5, S_SPINE3, "shirt")
        self.limb([(0, 1.7, 79.6), (0, 1.2, 82.6)], [3.9, 3.35], 1.2, S_NECK, "collar")
        self.limb([(0, 1.3, 81), (0, 0.5, 87.5)], [2.95, 2.8], 0.1, S_NECK, "skin")
        # the arm, to a glove with a wide cuff
        self.ball((10.3, 1.8, 79.3), (3.0, 2.8, 2.9), 1.6, S_ARM, "shirt")
        self.limb([(10.4, 1.8, 79.0), (15.6, 1.8, 76.2), (21.2, 2.0, 73.0)], [2.6, 2.55, 2.0], 1.0, S_ARM, "shirt")
        self.limb([(21.2, 2.0, 73.0), (24.0, -0.4, 69.8), (27.0, -2.9, 66.3)], [2.05, 2.15, 1.6], 0.8, S_FORE, "shirt")
        elbow, wrist = np.array((21.4, 2.0, 72.8)), np.array((29.3, -4.8, 63.7))
        way = unit(wrist - elbow)
        cuff = Solid(True)
        cuff.limb([elbow + way * 5.4, elbow + way * 9.0, wrist], [2.75, 1.95, 1.45], 0, None, "glove")
        self.plate(cuff, 0.0, lambda p: 6.3 - (p - elbow) @ way, 0.0, S_FORE, "glove", 0.4)
        # the hand, half closed: up is the back of it, fore the thumb's side
        up, fore = np.array((0.77, 0.05, 0.64)), np.array((-0.34, -0.85, 0.41))
        fore = unit(fore - way * (fore @ way))
        up = np.cross(fore, way) * np.sign(np.cross(fore, way) @ up)
        knuckles = np.array((33.1, -8.3, 59.4)) + up * 0.3
        self.block((wrist + knuckles) / 2 + way * 0.2, (1.85, 0.85, 3.1), 0.8, 0.7, S_HAND, "glove", axes=[fore, up, way])
        for i, o in enumerate((1.45, 0.50, -0.45, -1.35)):
            long = (2.2, 2.45, 2.3, 1.9)[i]
            a = knuckles + fore * o - way * (0.25 * abs(o - 0.4))
            b = a + unit(way - 0.12 * up) * long
            c = b + unit(way - 0.55 * up) * long * 0.8
            e = c + unit(way - 1.2 * up) * long * 0.6
            self.limb([a, b, c, e], [0.72, 0.64, 0.56, 0.42], 0.18, S_FINGERS, "glove")
        t = wrist + way * 1.8 + fore * 1.6 - up * 0.2
        self.limb([t, t + way * 1.9 + fore * 1.5 - up * 0.5, t + way * 4.1 + fore * 1.9 - up * 1.2], [1.05, 0.85, 0.6], 0.5, S_HAND, "glove")
        # the legs
        for s in (self, leg):
            s.limb([(4.9, 1.2, 47.5), (5.7, 0.8, 38.0), (6.2, 0.0, 29.0)], [4.5, 3.95, 3.15], 2.0, S_THIGH, "trousers")
        for s in (self, shin):
            s.limb([(6.2, 0.0, 28.5), (5.9, 1.4, 20.0), (5.5, 3.0, 11.0)], [3.15, 2.95, 2.6], 1.2, S_CALF, "trousers")
            s.ball((5.9, 3.0, 20.5), (2.7, 2.6, 5.5), 1.5, S_CALF, "trousers")
        # the boots
        shaft = Solid(True)
        shaft.limb([(5.6, 3.0, 15.0), (5.5, 3.2, 9.5), (5.4, 3.9, 4.5)], [3.75, 2.95, 2.75], 0, None, "boot")
        self.plate(shaft, 0.0, lambda p: p[..., 2] - 13.6 - 0.12 * (p[..., 1] - 3), 0.0, S_CALF, "boot", 0.5)
        # the cuff, turned down over its top
        self.plate(shaft, 0.45, lambda p: np.abs(p[..., 2] - 12.75 - 0.12 * (p[..., 1] - 3)) - 0.85, 0.0, S_CALF, "boot", 0.3)
        # the foot: a heel cup and an instep over a toe box that is flat on top and square at its end
        foot = Solid(True)
        foot.ball((5.45, 4.4, 3.7), (2.2, 2.2, 2.6), 0, None, "boot")
        foot.limb([(5.45, 3.4, 6.4), (5.75, 0.6, 4.4)], [2.6, 2.3], 0.8, None, "boot")
        foot._put(BOOT.upper, 0.9, None, "boot", False)
        self.plate(foot, 0.0, lambda p: BOOT.top(p[..., 1]) - 0.25 - p[..., 2], 0.8, S_FOOT, "boot", 0.3)
        # and under it the sole: a welt standing out round it, a heel, and the arch between them off the ground
        self._put(BOOT.sole, 0.0, S_FOOT, "sole", False)
        # the plates: a breast and back in one, with a ridge down it, and more on his thighs, knees and shins
        chest = Solid(True)
        chest.shapes = [s for s in trunk.shapes if s[3] == "shirt"]
        chest.ball((0, -1.6, 70.5), (8.0, 5.6, 8.0), 1.5)
        chest.limb([(0, -5.0, 75.5), (0, -6.6, 71.0), (0, -5.4, 64.0)], [0.5, 0.8, 0.6], 1.6)

        def torso(p):
            x, y, z = np.abs(p[..., 0]), p[..., 1], p[..., 2]
            low = 67.0 - 4.8 * soft(x, 0.4, 6.4) - 1.5 * soft(y, 0, 4) * soft(x, 6, 0)
            neck = (4.2 if plain else 5.3) - np.sqrt(x ** 2 + (0.85 * (y - 1.0)) ** 2 + (1.1 * (z - 82.6)) ** 2)
            arm = 4.3 - np.sqrt((x - 12.2) ** 2 + (0.9 * (y - 1.8)) ** 2 + (z - 77.4) ** 2)
            return np.maximum(np.maximum((low - z) * 0.8, neck), arm)

        def thigh(p):
            x, y, z = np.abs(p[..., 0]), p[..., 1], p[..., 2]
            side = 0.4 - ((x - 5.6) * 0.42 - (y - 0.8) * 0.91)
            return np.maximum(np.maximum(side, (31.8 - z) * 0.95), (z - 44.6 - 0.45 * (x - 5.6)) * 0.9)

        def shins(p):
            x, y, z = np.abs(p[..., 0]), p[..., 1], p[..., 2]
            side = 0.2 - ((x - 5.9) * 0.12 - (y - 1.6 + 0.1 * (z - 20)) * 0.99)
            return np.maximum(np.maximum(side, 12.2 - z), z - 25.2 + 0.35 * np.abs(x - 6.1))
        self.steel(chest, 0.55 if plain else 0.7, torso)
        self.steel(leg, 0.5, thigh)
        self.steel(shin, 0.55, shins)
        self.ball((6.3, -1.45, 28.3), (3.0, 2.5, 2.9), 0.15, S_CALF, "steel")
        self.plate(trunk, 0.5, lambda p: np.abs(p[..., 2] - 55.6 + 0.10 * p[..., 1]) - 1.25, 0.0, None, "leather")
        if not plain:
            at = front(self, 0, 55.9)
            self.block(at, (1.5, 0.45, 1.35), 0.2, 0.0, None, "brass")
            self.block(at, (0.85, 1.2, 0.75), 0.2, 0.0, None, "leather", cut=True)
            self.block(at + (0, -0.1, 0), (0.17, 0.4, 0.9), 0.1, 0.0, None, "brass")
            # belts crossed on his back, and the boots' straps
            line = [front(self, x, z, 20.0, 0.0) for x, z in ((7.2, 77.8), (4.8, 75.6), (2.4, 73.2), (0.0, 70.8), (2.4, 68.4), (4.8, 66.0), (7.0, 63.8))]
            for a, b in zip(line, line[1:]):
                self.limb([a - (0, 0.35, 0), b - (0, 0.35, 0)], [0.95, 0.95], 0.0, None, "leather")
            self.plate(shaft, 0.35, lambda p: np.abs(p[..., 2] - 8.4 + 0.25 * (p[..., 1] - 3)) - 0.75, 0.0, None, "leather")
            self.ball((8.6, 2.6, 8.5), (0.5, 0.9, 0.9), 0.0, None, "brass")

    def steel(self, over, thick, region):
        self.plate(over, thick, region)
        self.plates.append((over, thick, region))

    def edge(self, p):
        """How far in from its edge a place on a plate is (less than 0), and which plate: -1, none."""
        p = self._in(p)
        off = [np.abs(o._far(p) - t) for o, t, _ in self.plates]
        which = np.argmin(off, axis=0)
        r = np.choose(which, [f(p) for _, _, f in self.plates])
        on = (np.min(off, axis=0) < 0.45) & (r < 0.3)
        return np.where(on, r, 9.0), np.where(on, which, -1)

    def along(self, p):
        """Where on his clothes a place is: how far along the limb, and how far round it."""
        x, y, z = p.T
        elbow = np.array((21.4, 2.0, 72.8))
        up, low = unit(elbow - (9.7, 1.7, 80.0)), unit(np.array((29.3, -4.8, 63.7)) - elbow)
        s = (p - elbow) @ up
        fore = s > 0
        s = np.where(fore, (p - elbow) @ low, s)
        out = p - elbow - s[:, None] * np.where(fore[:, None], low, up)
        a = np.arctan2(out[:, 1], out[:, 2]) * 2.3
        arm = x > 10.8 - 0.25 * (z - 76)
        leg = z < 46
        mid = np.where(leg, 5.8, 0.0)
        r = np.where(leg, 3.6, 8.2)
        return np.where(arm, s, z), np.where(arm, a, np.arctan2(x - mid, -(y - 1.0)) * r), arm, leg

    def rings(self, p):
        """Mail: how high the rings stand, 0..1."""
        s, a, arm, _ = self.along(p)
        out = np.zeros(len(p))
        turn = np.where(arm, 2 * np.pi * 2.3 / 18, 2 * np.pi * 8.2 / 64)
        for k in (0, 1):
            u = (a / turn + 0.5 * k) % 1 - 0.5
            v = (s / 0.86 + 0.5 * k) % 1 - 0.5
            d = np.sqrt(u ** 2 + (0.82 * v) ** 2)
            out = np.maximum(out, np.exp(-((d - 0.36) / 0.13) ** 2) * (0.72 + 0.28 * np.sign(k - 0.5) * np.sign(u)))
        return out

    def worked(self, p, _):
        w = self.stuffs(p)
        none = np.zeros(len(p))
        s, a, arm, leg = self.along(p)
        # cloth hangs in folds across the limb, most where it bends
        bend = np.where(arm, np.exp(-(s / 3.5) ** 2), np.where(leg, np.exp(-((s - 27) / 5) ** 2) + 0.8 * soft(s, 40, 47), 0.6 * soft(s, 66, 57)))
        sway = 1.6 * self.big.at(p, 5.0)
        q = np.stack([s + sway, 0.28 * a, np.full(len(p), 5.0) + 9 * arm + 17 * leg], -1)
        fold = 1 - 2.4 * np.abs(self.cloth.at(q, 2.6) + 0.25 * self.cloth.at(q + 9, 1.3))
        weave = self.cloth.at(p, 0.45)
        cloth = (0.14 + 0.24 * bend) * fold + 0.025 * weave
        seam = np.where(leg, np.abs(np.abs(a) - 5.5), 9.0)
        cloth = cloth - 0.12 * np.exp(-(seam / 0.16) ** 2)
        shirt, trousers, steel = w.get("shirt", none), w.get("trousers", none), w.get("steel", none)
        out = trousers * cloth
        out = out + shirt * (0.20 * self.rings(p) + 0.35 * (0.16 + 0.34 * bend) * fold if self.mail else cloth)
        out = out + w.get("collar", none) * 0.10 * self.cloth.fbm(p, 1.6, 2)
        crease = np.abs(self.big.fbm(p * np.array([1, 1, 1.6]), 2.4, 3))
        hide = w.get("glove", none) + w.get("boot", none) + w.get("leather", none)
        out = out + hide * (0.05 * self.cloth.fbm(p, 0.8, 2) - 0.03 * np.exp(-(crease / 0.05) ** 2))
        boot = w.get("boot", none)
        if boot.max() > 0.01:
            # the toe cap's seam across the foot, and the one up the back of the heel, each with its stitches
            x, y, z = np.abs(p[:, 0]), p[:, 1], p[:, 2]
            cap = np.abs(y - (-4.9 + 0.22 * (x - 6.5) ** 2 + 0.15 * (z - 3))) * (z > 1.2) + 9.0 * (z < 1.2)
            back = np.abs(x - 5.45) + 9.0 * ((y < 5.6) | (z > 13))
            seam = np.minimum(cap, back)
            stitch = np.exp(-((seam - 0.32) / 0.07) ** 2) * soft(np.abs((y + z) % 0.42 - 0.21), 0.12, 0.05)
            # creases where the foot bends, across the instep
            bend = soft(np.abs(y + 0.4), 1.5, 0.4) * soft(z, 3.0, 4.0) * soft(np.abs(self.cloth.at(p * np.array([1.6, 0.25, 0.6]), 1.0)), 0.12, 0.0)
            out = out + boot * (-0.08 * np.exp(-(seam / 0.08) ** 2) + 0.04 * stitch - 0.06 * bend)
        sole = w.get("sole", none)
        if sole.max() > 0.01:
            # the welt's stitches along the top of the sole, and the edge of the heel's stacked leather
            y, z = p[:, 1], p[:, 2]
            welt = np.exp(-((z - BOOT.top(y) + 0.18) / 0.08) ** 2) * soft(np.abs(y % 0.45 - 0.225), 0.13, 0.06)
            stack = np.exp(-((((z - 0.1) % 0.5) - 0.25) / 0.04) ** 2) * (y > 2.4)
            out = out + sole * (0.06 * welt - 0.04 * stack + 0.02 * self.cloth.at(p, 0.3))
        if steel.max() > 0.01:
            r, at = np.full(len(p), 9.0), steel > 0.01
            r[at], _ = self.edge(p[at])
            rim = 0.13 * np.exp(-((r + 0.28) / 0.2) ** 2) - 0.10 * np.exp(-((r + 0.72) / 0.12) ** 2)
            dent = -0.16 * soft(self.big.fbm(p + 60, 4.5, 2), 0.28, 0.6)
            stud = 0.17 * np.sqrt(np.clip(1 - (nearest(p, self.rivets) / 0.31) ** 2, 0, 1))
            out = out + steel * (np.where(r < 1, rim, 0) + dent + stud + 0.012 * self.cloth.at(p * np.array([1, 1, 0.2]), 0.3))
        return out


def pauldron():
    """The plate on his left shoulder, in three lames."""
    s = Solid()
    s.mid, s.up, s.out = np.array((11.2, 1.8, 78.3)), unit(np.array((0.42, 0.0, 0.91))), unit(np.array((0.91, 0.0, -0.42)))
    dome = Solid()
    dome.ball(s.mid, (5.0, 4.7, 4.5), 0, None, "steel", axes=[s.out, (0, 1, 0), s.up])
    s.region = lambda p: 0.9 - (p - s.mid) @ s.up + 0.10 * np.abs((p - s.mid) @ s.out)
    s.plate(dome, 0.0, s.region)
    s.rivets, noise = np.empty((0, 3)), Noise(44)

    def detail(p, _):
        t = (p - s.mid) @ s.out + 0.06 * (p[..., 1] - 1.8) ** 2
        lame = sum(0.16 * soft(t, c - 0.05, c + 0.05) * soft(t, c + 1.6, c) - 0.10 * np.exp(-((t - c) / 0.10) ** 2) for c in (0.2, 2.2))
        r = s.region(p)
        stud = 0.17 * np.sqrt(np.clip(1 - (nearest(p, s.rivets) / 0.31) ** 2, 0, 1))
        return lame + 0.12 * np.exp(-((r + 0.25) / 0.2) ** 2) + stud - 0.12 * soft(noise.fbm(p, 4, 2), 0.3, 0.6)
    s.detail = detail
    return s


def helm():
    """A barbute: (the solid, its outside alone)."""
    out = Solid(True)

    def dome(p):
        q = np.stack([p[..., 0] * 1.33, p[..., 1] + 0.1, np.where(p[..., 2] < 92.2, 0, p[..., 2] - 92.2)], -1)
        return (np.linalg.norm(q, axis=-1) - 6.55 - 0.02 * np.minimum(92.2 - p[..., 2], 0)) * 0.76
    out._put(dome, 0, S_HEAD, "steel", False)
    out.limb([(0, -5.9, 94.0), (0, -3.6, 97.7), (0, 0.0, 98.6), (0, 3.6, 97.6), (0, 6.0, 94.0)], [0.35] * 5, 1.1, S_HEAD, "steel")
    h = Solid(True)
    h.foot = lambda p: 81.7 + 2.9 * soft(p[..., 1], -2.0, 5.5) - p[..., 2]
    h.plate(out, 0.0, h.foot, round=0.1)
    h._put(lambda p: out._far(p) + 2.5, 0, None, "dark", True)
    h.block((0, -8, 90.85), (3.75, 7.0, 1.35), 0.35, 0, None, "steel", cut=True)
    h.block((0, -8, 80.0), (1.4, 7.0, 10.5), 0.1, 0, None, "steel", cut=True)
    h.rivets, noise = np.empty((0, 3)), Noise(47)

    def slot(p):
        """How far a place is from the edge of the slot for his face."""
        x, z = np.abs(p[..., 0]), p[..., 2]
        eyes = np.maximum(x - 3.75, np.abs(z - 90.85) - 1.35)
        return np.where(p[..., 1] < 0, np.minimum(eyes, np.maximum(x - 1.4, z - 90.5)), 9.0)
    h.slot = slot

    def detail(p, _):
        d = np.minimum(slot(p), -h.foot(p))
        rim = 0.12 * np.exp(-((d - 0.28) / 0.2) ** 2) - 0.09 * np.exp(-((d - 0.7) / 0.12) ** 2)
        stud = 0.15 * np.sqrt(np.clip(1 - (nearest(p, h.rivets) / 0.30) ** 2, 0, 1))
        return rim + stud - 0.15 * soft(noise.fbm(p, 4.2, 2), 0.3, 0.6)
    h.detail = detail
    return h, out


def helm_light(out):
    """Its light mesh, right half: rows of corners round it, and the slot's edges turned in."""
    def turn(deg, z):
        a, r = np.radians(deg), 20.0
        for _ in range(60):
            p = np.array([[r * np.sin(a), -0.1 - r * np.cos(a), z]])
            d = float(out.far(p)[0])
            if d < 1e-3:
                break
            r -= d
        return p[0]

    def foot(deg):
        z = 82.0
        for _ in range(8):
            p = turn(deg, z)
            z = 81.7 + 2.9 * soft(p[1], -2.0, 5.5)
        return p
    ways = (64, 80, 96, 112, 129, 146, 163, 180)
    slot, eyes = (1.4, 2.1, 2.9, 3.75), (0, 1.3, 2.6, 3.75)
    rows = [[np.array((0, 0, 98.95))],
            [turn(d, 98.1) for d in (0, 45, 90, 135, 180)],
            [turn(d, 96.6) for d in (0, 24, 48, 76, 104, 130, 156, 180)],
            [turn(d, 94.6) for d in (0, 16, 32, 48) + ways],
            [front(out, x, 92.2) for x in eyes] + [turn(d, 92.2) for d in ways],
            [front(out, x, 89.5) for x in slot] + [turn(d, 89.5) for d in ways],
            [front(out, x, 85.6) for x in slot] + [turn(d, 85.6) for d in ways],
            [front(out, x, 81.7) for x in slot] + [foot(d) for d in ways]]
    V, F, core = [], [], np.array((0, 0, 90.0))

    def face(ps, way):
        ps = [np.array(p, float) for p in ps]
        if np.cross(ps[1] - ps[0], ps[-1] - ps[0]) @ way < 0:
            ps = ps[::-1]
        n = len(V)
        V.extend(ps)
        F.extend([[n, n + i, n + i + 1] for i in range(1, len(ps) - 1)])

    def around(p):
        return np.arctan2(p[0], -p[1]) if np.hypot(p[0], p[1]) > 1e-6 else 0.0

    def strip(a, b):
        """Triangles between two rows, from the front round to the back."""
        i = k = 0
        while i < len(a) - 1 or k < len(b) - 1:
            down = i == len(a) - 1 or (k < len(b) - 1 and around(b[k + 1]) - around(a[i]) < around(a[i + 1]) - around(b[k]))
            ps = [a[i], b[k], b[k + 1] if down else a[i + 1]]
            face(ps, np.mean(ps, axis=0) - core)
            i, k = (i, k + 1) if down else (i + 1, k)
    for a, b in zip(rows, rows[1:]):
        strip(*((a[3:], b[3:]) if a is rows[4] else (a, b)))
    r3, r4, r5, r6 = rows[4:]
    deep = np.array((0, 2.4, 0))
    for line, way in ((r3[:4], (0, 0, -1)), (r3[3:4] + r4[3:4], (-1, 0, 0)), (r4[:4], (0, 0, 1)), ([r4[0], r5[0], r6[0]], (-1, 0, 0))):
        for a, b in zip(line, line[1:]):
            face([a, b, b + deep, a + deep], np.array(way, float))
    for a, b in zip(r6, r6[1:]):
        ins = [q * (0.66, 0.72, 1) + (0, 0, 0.0) for q in (a, b)]
        face([a, b, ins[1], ins[0]], np.array((0, 0, -1.0)))
    # its lining, behind his face, so that no daylight shows past it
    side = [np.array((4.3, -1.6, z)) for z in (94.5, 83.0)]
    face([(0, -1.6, 94.5), side[0], side[1], (0, -1.6, 83.0)], np.array((0, -1.0, 0)))
    V, back_ = np.unique(np.array(V).round(4), axis=0, return_inverse=True)
    return V, back_.reshape(-1)[np.array(F)]


def visage():
    """(his face down to the upper lip, his jaw)."""
    f, j = Solid(True), Solid(True)
    f.ball((0, 0.6, 91.0), (4.1, 4.4, 5.4), 0, S_HEAD)
    f.ball((0, -0.5, 88.0), (3.6, 3.6, 3.4), 1.0, S_HEAD)
    f.limb([(0.6, -3.85, 91.95), (3.0, -3.05, 92.05)], [0.68, 0.6], 0.6, S_HEAD)
    f.limb([(0, -3.7, 91.3), (0, -4.8, 88.9)], [0.42, 0.62], 0.45, S_HEAD)
    f.ball((0.55, -4.25, 88.6), (0.5, 0.55, 0.42), 0.3, S_HEAD)
    f.ball((2.3, -2.5, 89.0), (1.35, 1.2, 1.0), 0.9, S_HEAD)
    f.limb([(2.75, -2.55, 91.6), (2.85, -2.5, 90.6), (2.5, -2.75, 89.8)], [0.5, 0.52, 0.5], 0.8, S_HEAD)  # the bone round the eye
    f.limb([(1.2, -3.15, 90.0), (1.95, -3.12, 89.93), (2.65, -2.8, 90.1)], [0.42, 0.46, 0.42], 0.5, S_HEAD)  # his cheek, up to the lower lid
    f.ball((1.95, -3.75, 90.95), (0.95, 0.55, 0.42), 0.2, S_HEAD, None, cut=True)
    f.limb([(0, -3.75, 87.6), (1.1, -3.5, 87.3)], [0.65, 0.5], 0.6, S_HEAD)
    f.limb([(0.15, -4.12, 86.88), (1.4, -3.55, 86.82)], [0.27, 0.16], 0.3, S_HEAD, "lip")
    f.block((0, 0, 82.7), (9, 9, 4.0), 0.1, 0, None, "dark", cut=True)
    f.ball((0, -1.9, 86.2), (1.7, 1.5, 2.0), 0, S_HEAD, "dark")
    j.ball((0, -2.5, 84.8), (2.5, 1.85, 1.7), 0, S_JAW)
    j.ball((0, -3.85, 84.3), (1.2, 0.75, 0.8), 0.5, S_JAW)
    j.limb([(1.5, -2.4, 85.0), (3.0, -0.6, 86.8)], [1.1, 0.9], 0.9, S_JAW)
    j.limb([(0, -4.02, 86.28), (1.25, -3.5, 86.38)], [0.32, 0.18], 0.35, S_JAW, "lip")
    j.block((0, 0, 90.62), (9, 9, 4.0), 0.1, 0, None, "dark", cut=True)
    skin = Noise(51)
    f.detail = j.detail = lambda p, _: 0.035 * skin.fbm(p, 0.8, 3) - 0.05 * np.exp(-(np.abs(skin.fbm(p * np.array([0.5, 0.5, 1.6]), 1.9, 2)) / 0.05) ** 2) * soft(p[..., 2], 90, 92)
    return f, j


def eyeball():
    """A ball, so that it fills its lids however it turns. Its back, which is never seen, is left off."""
    s = Solid()
    s.ball(EYE, EYE_SIZE, 0, S_EYE, "eye")
    a = np.radians(np.linspace(-115, 115, EYE_ACROSS + 1))
    V = [EYE + (0, 0, EYE_SIZE), EYE - (0, 0, EYE_SIZE)]
    for up in np.radians(np.linspace(90, -90, EYE_ROWS + 2)[1:-1]):
        V += [EYE + EYE_SIZE * np.array((np.sin(t) * np.cos(up), -np.cos(t) * np.cos(up), np.sin(up))) for t in a]
    F, last = [], 2 + (EYE_ROWS - 1) * (EYE_ACROSS + 1)
    for i in range(EYE_ACROSS):
        F += [[0, 2 + i, 3 + i], [1, last + i + 1, last + i]]
        for u in range(2 + i, last + i, EYE_ACROSS + 1):
            d = u + EYE_ACROSS + 1
            F += [[u, d, d + 1], [u, d + 1, u + 1]]
    V, F = np.array(V), np.array(F)
    n = np.cross(V[F[:, 1]] - V[F[:, 0]], V[F[:, 2]] - V[F[:, 0]])
    F = np.where(((n * (V[F].mean(1) - EYE)).sum(1) < 0)[:, None], F[:, ::-1], F)
    return s, V, F


def between_lids(x, z):
    """How far out from the middle of his eye a place is, seen from the front: 1 at the edges of his lids."""
    x, z = (x - EYE[0]) / 0.60, z - EYE[2] - 0.06 * (x - EYE[0])
    high = np.where(z > 0, 0.33, 0.27)
    # the lids' edges are z = high * (1 - x * x): out along the line through a place, where it meets them
    b = np.abs(z) / high
    return (b + np.sqrt(b * b + 4 * x * x)) / 2


def lids():
    """The lids of an eye: a shell round the ball, open in front, whose back is lost in his face. And where its corners
    are when he blinks: the upper lid's edge down on the lower one's."""
    s = Solid()
    s.ball(EYE, LID_SIZE, 0, S_HEAD)
    n, rows, V, F = 16, (0, 0.25, 0.55, 1), [], []

    def out(way, far):
        """The shell's place that far round from the front, in radians, towards a way across it."""
        return EYE + LID_SIZE * np.array((way[0] * np.sin(far), -np.cos(far), way[1] * np.sin(far)))
    back, ways, edges = np.radians(118), [], []
    for t in np.radians(np.arange(n) * 360 / n):
        way = np.array((np.cos(t), np.sin(t)))
        edge = 1 / between_lids(EYE[0] + way[0], EYE[2] + way[1])
        x, z = way * edge
        ways.append(way)
        edges.append(np.arcsin(edge / LID_SIZE))
        V.append(EYE + (x, -np.sqrt((EYE_SIZE - 0.02) ** 2 - edge ** 2), z))  # its edge, turned in to the ball
        V += [out(way, edges[-1] + (back - edges[-1]) * k) for k in rows]
    V, high = np.array(V), len(rows) + 1
    shut = V.copy()
    for i in range(1, n // 2):
        low = n - i  # the corner under this one
        shut[high * i:high * i + 2] = V[high * low:high * low + 2]
        a, b = (V[high * at + e] - EYE for at, e in ((low, 1), (i, high - 1)))
        # over the ball, not through it: from the lower lid's edge up by way of the front
        front_ = unit(out(ways[i], edges[i]) - EYE)
        first, second = np.arccos(unit(a) @ front_), np.arccos(front_ @ unit(b))
        for k, part in enumerate(rows[1:-1]):
            far = part * (first + second)
            p, q, t, whole = (unit(a), front_, far, first) if far < first else (front_, unit(b), far - first, second)
            shut[high * i + 2 + k] = EYE + LID_SIZE * (np.sin(whole - t) * p + np.sin(t) * q) / np.sin(whole)
    for i in range(n):
        for k in range(high - 1):
            a, b = high * i + k, high * ((i + 1) % n) + k
            F += [[a, b + 1, b], [a, a + 1, b + 1]]
    return s, V, np.array(F), shut


# What each wears. Bob: green cloth, etched steel. Fred: olive cloth bound with linen, red enamel. Jeff: mail and black hide.
OUTFITS = ({"shirt": (44, 62, 52), "collar": (36, 50, 43), "trousers": (70, 54, 44), "leather": (76, 56, 40), "skin": (190, 140, 108),
            "hair": (70, 48, 32), "iris": (92, 110, 104)},
           {"shirt": (112, 92, 54), "collar": (88, 70, 42), "trousers": (84, 78, 56), "leather": (70, 44, 30), "skin": (182, 130, 98),
            "hair": (56, 36, 24), "iris": (84, 104, 122)},
           {"shirt": (150, 152, 158), "collar": (74, 52, 38), "trousers": (40, 38, 38), "leather": (56, 44, 36), "skin": (98, 68, 52),
            "hair": (24, 20, 18), "iris": (70, 46, 30)})
S_BODY, S_PAULDRON, S_HELM, S_FACE, S_CHIN, S_EYEBALL, S_LIDS = range(7)


def scroll(turns=1.6, big=1.5):
    """A vine's curl, drawn from its middle out: places in a plane."""
    t = np.linspace(0.15, 1, 60)
    return np.stack([big * t * np.cos(turns * 2 * np.pi * t), big * t * np.sin(turns * 2 * np.pi * t)], -1)


def soldier():
    man, plain = Man(), Man(plain=True)
    cap, (helmet, outside), (face, jaw), (ball, EV, EF), (lid, LV, LF, shut) = pauldron(), helm(), visage(), eyeball(), lids()
    V, Q = plain.mesh((-0.8, -12.0, -0.5), (39.0, 10.5, 88.5), 0.4)
    CV, CQ = cap.mesh((4.5, -4.5, 73.0), (18.0, 8.0, 84.5), 0.35)
    HV, HF = helm_light(outside)
    FV, FQ = face.mesh((-0.5, -6.2, 83.5), (4.6, 0.6, 97.0), 0.17)
    JV, JQ = jaw.mesh((-0.5, -5.4, 82.8), (4.6, 1.0, 87.2), 0.17)
    keep = [((34.0, -8.8, 58.5), 4.5, 0.85), ((6.6, -4.5, 1.5), 3.5, 0.9), ((5.5, 3.5, 2.0), 3.5, 0.85), ((0, 0, 72), 9.0, 0.2)]
    low = lighten([{"V": V, "Q": Q, "triangles": 1200, "half": True, "keep": keep, "force": 2.0},
                   {"V": CV, "Q": CQ, "triangles": 64, "sharp": 1.1},
                   {"V": HV, "Q": HF, "triangles": None, "sharp": 1.25},
                   {"V": FV, "Q": FQ, "triangles": 150, "half": True, "sharp": 2.4, "keep": [((1.6, -3.8, 90), 2.2, 0.7)], "force": 2.0},
                   {"V": JV, "Q": JQ, "triangles": 130, "half": True, "sharp": 2.0},
                   {"V": EV, "Q": EF, "triangles": None, "sharp": 3.5},
                   {"V": LV, "Q": LF, "triangles": None, "sharp": 3.0}])
    # (his face takes a wider one: where its light breaks at an edge, his skin shows a line)
    low = Low(*low, half=(S_BODY, S_HELM, S_FACE, S_CHIN), crease=np.where(np.isin(low[3], (S_FACE, S_CHIN)), 85, 62))
    bake = Bake(low, 384 if DRAFT else 1024)
    piece, n = bake.piece, len(bake.P)
    solids = (man, cap, helmet, face, jaw, ball, lid)

    # rivets stand along the plates' edges
    def seat(solid, p):
        for _ in range(6):
            p = p - solid.slope(p) * solid.far(p)[:, None] * 0.9
        return p
    p = seat(man, bake.P[piece == S_BODY])
    r, which = man.edge(p)
    line = (np.abs(r + 1.15) < 0.12) & (which >= 0)
    man.rivets = np.concatenate([spaced(p[line & (which == k)], 2.6) for k in (1, 2)])
    p = seat(cap, bake.P[piece == S_PAULDRON])
    cap.rivets = spaced(p[np.abs(cap.region(p) + 1.0) < 0.12], 2.4)
    p = bake.P[piece == S_HELM]
    d = np.minimum(helmet.slot(p), -helmet.foot(p))
    helmet.rivets = seat(outside, spaced(p[(np.abs(d - 1.1) < 0.1) & (outside.far(p) > -0.15)], 2.5))

    P, light = np.zeros((n, 3)), np.zeros(n)
    N, out = {False: np.zeros((n, 3)), True: np.zeros((n, 3))}, {False: np.zeros(n), True: np.zeros(n)}
    stuffs = {s: np.zeros(n) for s in ("shirt", "collar", "trousers", "leather", "glove", "boot", "sole", "steel", "brass", "skin", "lip", "dark", "eye")}
    for k, solid in enumerate(solids):
        at = piece == k
        # (his lids are not among his face, which would blacken them where they sink into it)
        others = {S_BODY: (cap, helmet), S_PAULDRON: (man,), S_HELM: (), S_FACE: (helmet, jaw), S_CHIN: (helmet, man), S_EYEBALL: (face,), S_LIDS: ()}[k]
        P[at], N[False][at], light[at], out[False][at], _ = bake.onto(solid, at, among=others, reach=2.0 if k == 0 else 0.9)
        N[True][at], out[True][at] = N[False][at], out[False][at]
        for s, w in solid.stuffs(P[at], 0.08 if k < 2 else 0.05).items():
            stuffs[s][at] = w
    # his mouth, behind his lips: its shape is so near his face's that it is taken for skin
    behind = (P[:, 1] > -3.55) & (np.abs(P[:, 0]) < 2.0)
    inside = behind & ((piece == S_FACE) & (P[:, 2] < 86.73) | (piece == S_CHIN) & (N[False][:, 2] > 0.6) & (P[:, 2] > 86.0))
    for s in stuffs:
        stuffs[s][inside] = s == "dark"
    # and past its corners his jaw is skin, up to where it is cut off
    cheek = (piece == S_CHIN) & (np.abs(P[:, 0]) > 1.5)
    stuffs["skin"][cheek] += stuffs["dark"][cheek]
    stuffs["dark"][cheek] = 0
    man.mail = True
    at = np.zeros(n, bool)
    at[np.nonzero(piece == S_BODY)[0]] = stuffs["shirt"][piece == S_BODY] > 0.01
    _, N[True][at], _, out[True][at], _ = bake.onto(man, at)
    man.mail = False
    # the helm's own inside, past the thickness of its edge
    at = piece == S_HELM
    inner = soft(-outside.far(P[at]), 0.4, 0.6)
    stuffs["dark"][at], stuffs["steel"][at] = inner, 1 - inner

    big, grain = Noise(61), Noise(62)
    patch, speck = big.fbm(P, 8, 4), grain.fbm(P, 1.1, 4)
    x, y, z = P.T
    # where on a plate a place is, for what is worked into it
    r, which = np.full(n, 9.0), np.full(n, -1)
    at = piece == S_BODY
    r[at], which[at] = man.edge(P[at])
    r[piece == S_PAULDRON], which[piece == S_PAULDRON] = cap.region(P[piece == S_PAULDRON]), 3
    rivets = nearest(P, np.concatenate([man.rivets, cap.rivets, helmet.rivets]))
    # enamel, its edge bitten into by keys of steel
    panel = np.isin(which, (1, 2, 3))
    line = panel & (np.abs(r + 1.75) < 0.1)
    keys = nearest(P, spaced(P[line], 1.25))
    enamel = panel * soft(r, -1.68, -1.76) * soft(keys, 0.34, 0.42)
    # the etching: curls up his shins, one on each thigh and shoulder
    curl, art = scroll(), []
    for cx, cz, sx, sz, g in ((1.35, 21.2, 1, 1, 0.85), (-1.35, 21.2, -1, 1, 0.85), (1.2, 17.2, 1, -1, 0.75), (-1.2, 17.2, -1, -1, 0.75)):
        art.append(curl * (sx * g, sz * g) + (cx, cz))
    art.append(np.stack([np.zeros(40), np.linspace(14.5, 23.5, 40)], -1))
    shin = nearest(np.stack([x - 6.0, z, 0 * z], -1), np.concatenate([np.c_[a, np.zeros(len(a))] for a in art]))
    art = [curl * (1.2, 1.2) + (0.2, 40.0), curl * (-1.2, -1.2) + (0.2, 36.4)]
    thigh = nearest(np.stack([x - 6.6, z, 0 * z], -1), np.concatenate([np.c_[a, np.zeros(len(a))] for a in art]))
    etched = np.where(which == 2, shin, np.where(which == 1, thigh, 9.0)) * np.where(r < -1.3, 1, 9)
    dice, plated = np.random.default_rng(8), np.nonzero(stuffs["steel"] > 0.9)[0]
    lines = []
    for at in dice.choice(plated, 90):
        way = unit(np.cross(bake.N[at], dice.normal(size=3)))
        lines.append(P[at] + way * np.linspace(0, dice.uniform(0.5, 2.6), 60)[:, None])
    scratch = soft(nearest(P, np.concatenate(lines)), 0.075, 0.02) * soft(speck, -0.5, 0.1)
    s, a, arm, leg = man.along(P)
    bound = (piece == S_BODY) * np.maximum(arm * soft(np.abs(s + 3.2 + 0.25 * np.sin(a)), 1.35, 1.2), 0)
    wraps = 0.5 + 0.5 * np.cos((s + 0.3 * a) * 2 * np.pi / 0.75)
    nailed = (np.abs(np.abs(a) - 6.6) < 0.45) & leg & (piece == S_BODY)

    def dress(k):
        c, mail = OUTFITS[k], k == 2
        o = out[mail]
        high, deep = soft(-o, 0.1, 1.4), soft(o, 0.15, 1.3)

        def cloth(colour, dirty):
            a = np.array(colour, float)
            a = mix(a, a * 0.62, 0.7 * soft(patch, 0.0, 0.5))
            a = mix(a, a * 1.30 + 10, 0.45 * high)
            return mix(a, (84, 72, 56), dirty * soft(speck + patch, -0.1, 0.7))
        hue = {"trousers": cloth(c["trousers"], 0.35), "collar": cloth(c["collar"], 0.1), "leather": cloth(c["leather"], 0.15),
               "glove": cloth((112, 84, 62), 0.15), "boot": cloth((72, 50, 34), 0.4), "shirt": cloth(c["shirt"], 0.12)}
        # the sole darker than the boot, its welt lighter where it is worn, and its underside scuffed
        welt = soft(z, BOOT.top(y) - 0.45, BOOT.top(y) - 0.1)
        sole = mix(cloth((36, 27, 21), 0.15), (84, 64, 46), 0.4 * welt)
        hue["sole"] = mix(sole, (70, 62, 52), 0.5 * soft(BOOT.bottom(y) + 0.25 - z, 0, 0.2))
        if k == 1:
            linen = mix((186, 178, 158), (120, 108, 88), 0.6 * (1 - wraps) + 0.3 * soft(patch, 0, 0.5))
            hue["shirt"] = mix(hue["shirt"], linen, bound)
        ring = np.zeros(n)
        if mail:
            at = stuffs["shirt"] > 0.01
            ring[at] = man.rings(P[at])
            hue["shirt"] = mix((34, 32, 32), mix((150, 151, 154), (120, 100, 82), 0.5 * soft(patch, 0.15, 0.5)), ring)
        steel = mix((176, 177, 178), (132, 132, 134), 0.55 * soft(patch, -0.1, 0.5))
        steel = mix(steel, (214, 214, 212), 0.55 * high)
        steel = mix(steel, (96, 78, 60), 0.55 * np.maximum(deep, 0.5 * soft(speck + 0.6 * patch, 0.25, 0.7)))
        steel = mix(steel, (76, 66, 58), 0.6 * np.exp(-((rivets - 0.36) / 0.10) ** 2))
        steel = mix(steel, (90, 88, 86), 0.55 * scratch)
        paint = np.zeros(n)
        if k == 1:
            paint = enamel * (1 - 0.8 * soft(speck + 0.4 * patch, 0.42, 0.5))
            steel = mix(steel, mix((112, 22, 18), (74, 13, 13), soft(patch, -0.2, 0.5)), paint)
        else:
            steel = mix(steel, (70, 66, 64), 0.8 * soft(etched, 0.17, 0.08))
        hue["steel"] = steel
        hue["brass"] = mix((176, 136, 62), (92, 64, 30), 0.7 * deep + 0.2 * soft(speck, 0, 0.5))
        skin = np.array(c["skin"], float)
        flush = np.maximum(np.exp(-((P - (0, -5.2, 88.8)) ** 2).sum(1) / 1.2), 0.6 * np.exp(-((P - (2.3, -3.6, 88.9)) ** 2 * (1, 1, 1.5)).sum(1) / 1.5))
        skin = mix(skin, skin * (1.02, 0.78, 0.72), 0.6 * flush)
        beard = (0.35, 0.60, 0.45)[k] * soft(z, 88.2, 87.2) * soft(z, 81.5, 83.5) * (0.7 + 0.6 * speck)
        skin = mix(skin, np.array(c["hair"], float) + 18, np.clip(beard, 0, 1) * (y < 0))
        brow = np.exp(-(((z - 92.0 + 0.18 * (np.abs(x) - 1.9) ** 2 * 0.5) / 0.30) ** 2)) * soft(np.abs(x), 0.5, 0.8) * soft(np.abs(x), 3.4, 2.9) * (y < -1.5)
        skin = mix(skin, c["hair"], 0.9 * brow * (0.8 + 0.4 * speck).clip(0, 1) * (piece == S_FACE))
        # lashes, and the shadow the lids lie in
        ring_ = between_lids(x, z)
        near = np.isin(piece, (S_FACE, S_LIDS)) * (y < -2) * soft(ring_, 2.0, 1.0)
        skin = mix(skin, skin * (0.72, 0.60, 0.57), 0.4 * near)
        skin = mix(skin, np.array(c["hair"], float) * 0.4, (piece == S_LIDS) * soft(ring_, 1.22, 1.06) * np.where(z > EYE[2], 0.95, 0.45))
        hue["skin"] = skin * (1 + 0.05 * speck)[:, None]
        hue["lip"] = mix(skin * (0.86, 0.68, 0.63), skin * 0.5, 0.4 * soft(speck, 0, 0.6))
        teeth = np.isin(piece, (S_FACE, S_CHIN)) * soft(y, -2.6, -3.0) * soft(np.abs(x), 1.5, 1.2) * soft(np.abs(z - 86.7), 0.42, 0.28)
        hue["dark"] = mix((17, 9, 8), (190, 178, 154), 0.95 * teeth)
        d = np.linalg.norm((P - EYE)[:, [0, 2]], axis=1)
        eye = mix((206, 198, 188), (150, 96, 84), 0.5 * soft(d, 0.36, 0.62))
        eye = mix(eye, mix(c["iris"], np.array(c["iris"]) * 0.35, soft(np.abs(d - 0.19), 0.08, 0.15)), soft(d, 0.33, 0.30) * (y < EYE[1]))
        eye = mix(eye, (8, 7, 7), soft(d, 0.15, 0.125) * (y < EYE[1]))
        eye = mix(eye, (240, 240, 238), soft(np.hypot(x - EYE[0] + 0.09, z - EYE[2] - 0.10), 0.07, 0.04) * (y < EYE[1]))
        eye = eye * (1 - 0.40 * soft(z - EYE[2], 0.10, 0.40))[:, None]
        hue["eye"] = eye
        colour = sum(stuffs[s][:, None] * a for s, a in hue.items())
        if k == 2:
            stud = nailed * soft(np.hypot(np.abs(a) - 6.6, (z + 1.3) % 2.6 - 1.3), 0.44, 0.34) * stuffs["trousers"]
            colour = mix(colour, (196, 194, 188), stud)
        else:
            stud = np.zeros(n)
        colour = colour * (1 + 0.05 * speck)[:, None]
        shade = soft(light, 0.0, 0.95) * 0.78 + 0.22
        shade = np.where(np.isin(piece, (S_FACE, S_CHIN, S_EYEBALL, S_LIDS)), 0.45 + 0.55 * shade, shade)
        shade = shade * (1 - 0.32 * deep)
        shade = np.maximum(shade, 0.62 * teeth * stuffs["dark"])  # or they are as dark as the mouth
        colour = colour * mix((0.80, 0.86, 1.0), 1.0, shade) * (0.2 + 0.8 * shade)[:, None]
        rough = sum(stuffs[s] * a for s, a in {
            "shirt": 0.88 + 0.08 * speck if not mail else 0.62 - 0.18 * ring, "trousers": 0.86 if not mail else 0.52 + 0.2 * speck, "collar": 0.8,
            "leather": 0.55 + 0.2 * speck, "glove": 0.62 + 0.2 * speck, "boot": 0.60 + 0.25 * speck, "sole": 0.78 + 0.1 * speck,
            "steel": 0.34 + 0.16 * soft(patch, -0.3, 0.5) + 0.25 * deep + 0.2 * soft(speck, 0.2, 0.7) - 0.06 * high, "brass": 0.35,
            "skin": 0.55 + 0.1 * speck, "lip": 0.42, "dark": 0.8, "eye": 0.08}.items())
        rough = rough + (0.22 - rough) * paint
        metal = stuffs["steel"] * (1 - paint) * (1 - 0.6 * deep) + stuffs["brass"] + 0.8 * ring * stuffs["shirt"] + stud
        return picture(bake.fill(colour)), dull(bake, rough, METAL * metal)
    worn = [dress(k) for k in range(3)]
    pictures = {"soldier1.jpg": worn[0][0], "soldier_normal.jpg": picture(bake.normals(N[False])), "soldier_rough.jpg": worn[0][1]}
    for f, p in {"soldier2.jpg": worn[1][0], "soldier2_rough.jpg": worn[1][1], "soldier3.jpg": worn[2][0], "soldier3_rough.jpg": worn[2][1],
                 "soldier3_normal.jpg": picture(bake.normals(N[True]))}.items():
        p.save(os.path.join(folder("soldier"), f), quality=95 if "normal" in f else 92, subsampling=0)

    F = low.F
    names = len(original("soldier").rest()[0])
    J, W = np.zeros((len(low.P), 4), int), np.zeros((len(low.P), 4))
    W[:, 0] = 1
    at = low.piece == S_BODY
    J[at], W[at] = man.weights(low.P[at] + (1e-4, 0, 0), names, 0.9)
    J[low.piece == S_PAULDRON, :2], W[low.piece == S_PAULDRON, :2] = (S_CLAV[0], S_ARM[0]), 0.5
    for k, bone in ((S_HELM, S_HEAD), (S_FACE, S_HEAD), (S_CHIN, S_JAW), (S_LIDS, S_HEAD), (S_EYEBALL, S_EYE[0])):
        J[low.piece == k, 0] = bone
    # a blink: where his lids go, and which way they then face
    at = np.nonzero(low.piece == S_LIDS)[0]
    corner = np.linalg.norm(low.P[at][:, None] - LV, axis=-1).argmin(1)
    move, turn = np.zeros((2, len(low.P), 3))
    move[at] = (shut - LV)[corner]
    turn[at] = (unit(shut - EYE) - unit(LV - EYE))[corner]
    pair = np.arange(names)
    for a, b in (S_CLAV, S_ARM, S_FORE, S_HAND, S_FINGERS, S_THIGH, S_CALF, S_FOOT, S_EYE):
        pair[a], pair[b] = b, a
    flip = np.array((-1, 1, 1))
    low.F = np.concatenate([F, F[:, ::-1] + len(low.P)])
    low.P, low.N, low.T = (np.concatenate([a, a * flip]) for a in (low.P, low.N, low.T))
    low.uv, low.w = np.concatenate([low.uv, low.uv]), np.concatenate([low.w, -low.w])
    blink = [np.concatenate([a, a * flip]) for a in (move, turn)]
    save("soldier", low, np.concatenate([J, pair[J]]), np.concatenate([W, W]), pictures, metal=1.0, shapes={"blink": blink})


# The frog: a leopard frog, wet and spotted, with eyes that stand up out of its head and webbed hind feet. Its bones
# are the original's few: the rump, the body and the head ride one each, and each leg a chain. Each piece of flesh
# rides the bone that runs from the joint at its near end, as the original's did.

# its bones, as (its left, its right)
F_RUMP, F_BODY, F_HEAD = 0, 1, 2
F_ARM, F_FORE, F_HAND = (9, 5), (10, 6), (11, 7)
F_HIP, F_THIGH, F_SHIN, F_FOOT = (17, 12), (18, 13), (19, 14), (20, 15)
F_CHEST = (8, 4)  # where the arms hang from: no flesh of its own
# its left joints (the original's rest places, x > 0)
F_SHOULDER, F_ELBOW, F_WRIST = np.array((1.99, -1.6, 1.6)), np.array((3.48, -0.6, 0.97)), np.array((4.23, -1.95, 0.22))
F_HIPJ, F_KNEE, F_ANKLE, F_TOES = (np.array((4.49, 1.58, 2.9)), np.array((2.01, 5.97, 1.8)),
                                   np.array((2.35, 6.56, 0.13)), np.array((6.11, 5.33, 0.16)))
F_EYE = np.array((1.42, -3.75, 3.05))


def _fan(base, way, spread, lengths, lift=0.0):
    """Toes from base, about way (in x, y), spread over angles (degrees): each its tip."""
    tips = []
    a0 = np.arctan2(way[1], way[0])
    for a, L in zip(np.radians(spread), lengths):
        d = np.array((np.cos(a0 + a), np.sin(a0 + a), 0.0))
        tips.append(base + d * L + (0, 0, lift))
    return tips


def _web(o, a, b, thick):
    """A thin sheet over the triangle o, a, b, its far edge bitten into."""
    e0, e1 = a - o, b - o
    n = unit(np.cross(e0, e1))
    u = unit(e0)
    v = np.cross(n, u)
    A, B = np.array((e0 @ u, e0 @ v)), np.array((e1 @ u, e1 @ v))
    bite = (A + B) / 2 * 1.08
    r = np.linalg.norm(A - B) * 0.36

    def fn(p):
        q = p - o
        x, y, z = q @ u, q @ v, q @ n
        pt = np.stack([x, y], -1)
        d = np.full(x.shape, -1e3)
        for s0, s1 in ((np.zeros(2), A), (A, B), (B, np.zeros(2))):
            e = s1 - s0
            side = (e[0] * (pt[..., 1] - s0[1]) - e[1] * (pt[..., 0] - s0[0])) / np.linalg.norm(e)
            d = np.maximum(d, side if (A[0] * B[1] - A[1] * B[0]) < 0 else -side)
        d = np.maximum(d, r - np.linalg.norm(pt - bite, axis=-1))
        return np.sqrt(np.maximum(d, 0) ** 2 + z ** 2) - thick
    return fn


def frog_body():
    f = Solid(mirror=True)
    # the trunk, broad and low, and the rump, rounded over the hips
    f.ball((0, 0.6, 1.95), (2.45, 3.6, 1.45), 0, F_BODY)
    f.ball((0, 3.3, 2.15), (2.1, 2.0, 1.45), 1.2, F_RUMP)
    f.ball((0, 2.4, 2.6), (1.5, 1.6, 1.0), 1.0, F_RUMP)          # the hump over its hips
    f.ball((0, -1.0, 1.25), (2.2, 2.4, 0.95), 1.0, F_BODY)        # the belly, fuller below the chest
    # the head: wide, flat and blunt, the jaw under it
    f.ball((0, -3.55, 2.0), (2.35, 2.2, 1.15), 1.3, F_HEAD)
    f.ball((0, -5.35, 1.85), (1.55, 1.2, 0.78), 1.0, F_HEAD)
    f.ball((0, -4.0, 1.25), (2.05, 2.35, 0.62), 0.8, F_HEAD)      # the throat
    # the eyes in their lids, the drums behind them, and the nostrils
    f.ball(F_EYE + (0, 0.05, -0.2), (0.98, 1.08, 0.75), 0.5, F_HEAD)
    f.ball(F_EYE + (0.1, -0.02, 0.22), 0.74, 0.0, F_HEAD, "eye")
    f.ball((1.93, -2.3, 2.2), (0.1, 0.6, 0.56), 0.12, F_HEAD, "drum")
    f.ball((0.52, -5.95, 2.35), (0.16, 0.13, 0.12), 0.1, F_HEAD, "dark", cut=True)
    # the mouth: a line round the jaw, and the lip over it
    mouth = [np.array((2.15 * np.sin(t), -3.0 - 2.75 * np.cos(t) ** 0.8, 1.55 + 0.1 * np.cos(t))) for t in np.linspace(0, 1.55, 8)]
    f.limb([m * (1.02, 1, 1) + (0, -0.05, 0) for m in mouth], [0.07] * 8, 0.05, F_HEAD, "dark", cut=True)
    # the folds down each side of its back
    f.limb([(1.5, -1.8, 2.9), (1.65, -0.4, 3.15), (1.6, 1.8, 3.3), (1.25, 3.8, 3.0)], [0.08, 0.13, 0.13, 0.07], 0.3, F_BODY, "fold")
    # the arms: short, the hands turned in, four fingers with pads
    f.limb([F_SHOULDER + (-0.5, 0, -0.1), F_SHOULDER + (0, 0, -0.15), F_ELBOW], [0.55, 0.5, 0.42], 0.7, F_ARM)
    f.limb([F_ELBOW, F_WRIST + (0, 0, 0.1)], [0.45, 0.32], 0.35, F_FORE)
    f.ball(F_WRIST + (0, -0.05, 0.05), (0.42, 0.4, 0.22), 0.25, F_HAND)
    for tip in _fan(F_WRIST, (0.15, -1.0), (-62, -22, 18, 52), (0.95, 1.2, 1.1, 0.8), -0.05):
        f.limb([F_WRIST + (0, 0, 0.05), tip], [0.15, 0.11], 0.12, F_HAND)
        f.ball(tip, (0.2, 0.2, 0.13), 0.08, F_HAND)
    # the legs: a great haunch, the shin folded under it, and the long foot
    f.limb([F_HIPJ + (-1.9, -0.6, -0.6), F_HIPJ + (-0.3, 0.2, -0.25), F_KNEE], [0.95, 0.95, 0.5], 0.9, F_THIGH)
    f.limb([F_KNEE, F_ANKLE + (0, 0, 0.2)], [0.58, 0.38], 0.4, F_SHIN)
    heel = F_ANKLE + (0, 0, 0.2)
    way = unit((F_TOES - F_ANKLE) * (1, 1, 0))
    arch = F_ANKLE + way * 1.6 + (0, 0, 0.18)
    f.limb([heel, arch], [0.36, 0.24], 0.3, F_FOOT)
    tips = _fan(arch, way[:2], (-48, -22, 0, 20, 42), (1.7, 2.3, 2.75, 2.2, 1.6), -0.08)
    for tip in tips:
        f.limb([arch, arch + (tip - arch) * 0.55 + (0, 0, 0.04), tip], [0.15, 0.12, 0.1], 0.12, F_FOOT)
        f.ball(tip, (0.19, 0.19, 0.12), 0.06, F_FOOT)
    # the webs between the toes, thin, and scalloped back from their tips
    for a, b in zip(tips, tips[1:]):
        f._put(_web(arch + (0, 0, -0.02), arch + (a - arch) * 0.9, arch + (b - arch) * 0.9, 0.055), 0.12, F_FOOT, "web", False)

    bumps = Noise(91)

    def detail(p, solid):
        back = soft(p[..., 2], 1.6, 2.6)
        d, own = _spots(p, 0.3, 96)
        warts = soft(0.32 + 0.1 * own - d, 0.0, 0.3) * (own > 0.55)
        return 0.018 * back * warts + 0.012 * bumps.fbm(p, 0.2, 2)
    f.detail = detail
    return f


def _spots(p, size, seed):
    """Distance (in cells) from each place to the nearest of a scatter of points, and that point's own number 0..1."""
    rng = np.random.default_rng(seed)
    jitter, own = rng.uniform(-0.38, 0.38, (16, 16, 16, 3)), rng.uniform(0, 1, (16, 16, 16))
    q = np.asarray(p) / size
    cell = np.floor(q).astype(int)
    best, which = np.full(len(q), 9.0), np.zeros(len(q))
    for o in np.ndindex(3, 3, 3):
        c = cell + np.array(o) - 1
        i = tuple((c % 16).T)
        d = np.linalg.norm(q - c - 0.5 - jitter[i], axis=1)
        closer = d < best
        best, which = np.where(closer, d, best), np.where(closer, own[i], which)
    return best, which


# yellow-green with olive spots (the original's first skin), and deep green with black ones (its second)
FROG_SKINS = ({"back": (98, 118, 48), "side": (132, 130, 74), "spot": (44, 56, 30), "rim": (164, 178, 98),
               "belly": (230, 224, 196), "fold": (188, 176, 104), "lip": (226, 218, 172), "iris": (206, 160, 60)},
              {"back": (40, 86, 36), "side": (72, 104, 54), "spot": (14, 22, 14), "rim": (92, 134, 64),
               "belly": (218, 218, 190), "fold": (120, 146, 74), "lip": (206, 214, 170), "iris": (196, 150, 64)})


def frog():
    body = frog_body()
    V, Q = body.mesh((-0.6, -7.2, -0.35), (8.4, 7.6, 4.6), 0.1)
    keep = [(list(at), r, w) for at, r, w in ((F_EYE, 1.3, 0.9), (F_WRIST, 1.4, 0.8), (F_ANKLE + (2.6, -0.6, 0), 2.4, 0.85),
                                               ((0, -5.6, 1.6), 1.4, 0.5))]
    low = Low(*lighten([{"V": V, "Q": Q, "triangles": 640, "half": True, "keep": keep, "force": 2.0, "sharp": 1.0}]), half=(0,))
    bake = Bake(low, 256 if DRAFT else 512)
    P, N, light, out, _ = bake.onto(body, np.ones(len(bake.P), bool), 1.0, 0.5)
    stuffs = {s: np.zeros(len(P)) for s in ("skin", "eye", "drum", "dark", "fold", "web")}
    stuffs.update(body.stuffs(P, 0.06))
    big, grain = Noise(92), Noise(93)
    patch, speck = big.fbm(P, 5, 4), grain.fbm(P, 0.5, 3)
    x, y, z = np.abs(P[:, 0]), P[:, 1], P[:, 2]
    up = N[:, 2]
    back = soft(up + 0.35 * soft(z, 1.2, 2.6), 0.05, 0.55)
    belly = soft(-up + 0.5 * soft(z, 1.3, 0.5), 0.35, 0.85) * (1 - soft(x, 3.0, 4.2))
    d, own = _spots(P * (1, 1, 1.6), 1.5, 94)
    d2, _ = _spots(P * (1, 1, 1.6) + 3, 0.62, 95)
    radius = 0.2 + 0.14 * own + 0.05 * grain.at(P, 0.4)
    spot = soft(radius - d, 0.0, 0.04) * (own > 0.25) * soft(back, 0.3, 0.7)
    spot = np.maximum(spot, soft(0.1 - d2, 0.0, 0.04) * soft(back, 0.2, 0.6) * 0.6 * (own < 0.5))
    rim = soft(radius + 0.07 - d, 0.0, 0.03) * (1 - spot) * (own > 0.25) * soft(back, 0.3, 0.7)
    # the pale line along its lip, and the bars across its shins
    lip = soft(0.16 - np.abs(z - 1.74 + 0.02 * y), 0.0, 0.08) * soft(-y, 2.2, 3.0) * soft(x, 0.8, 1.4)
    eye = F_EYE + (0.1, -0.02, 0.22)
    e = unit(np.stack([x, y, z], 1) - eye)
    look = unit(np.array((0.62, -0.18, 0.76)))
    across = unit(np.cross((0, 0, 1), look))
    rise = np.cross(look, across)
    u, v, facing = e @ across, e @ rise, e @ look
    iris_at = soft(facing, -0.35, -0.15)
    pupil = soft(1 - ((u / 0.5) ** 2 + (v / 0.24) ** 2), 0.0, 0.2) * soft(facing, 0.5, 0.65)
    ring = soft(facing, 0.05, -0.3)
    fleck = 0.6 + 0.4 * soft(grain.at(np.stack([u, v, facing], 1) * 14, 1.0), -0.4, 0.6)
    pictures = {}
    for k, c in enumerate(FROG_SKINS):
        skin = mix(c["side"], c["back"], back)
        skin = mix(skin, np.array(c["side"]) * 0.72, 0.45 * soft(patch, 0.0, 0.6))
        skin = mix(skin, np.array(c["side"]) * 0.8, 0.5 * (1 - back) * (1 - belly))
        skin = mix(skin, c["rim"], 0.3 * rim)
        skin = mix(skin, c["spot"], 0.92 * spot)
        skin = mix(skin, c["belly"], belly)
        skin = mix(skin, c["lip"], lip * (1 - belly))
        skin = mix(skin, c["fold"], 0.22 * stuffs["fold"])
        web = mix(np.array(c["side"]) * 1.05, c["spot"], 0.25 * soft(speck, 0.0, 0.6))
        iris = mix(np.array(c["iris"]) * 0.55, c["iris"], fleck)
        eyes = mix(mix(mix((24, 20, 14), iris, iris_at), (40, 30, 18), 0.7 * ring), (6, 5, 4), pupil)
        drum = mix(np.array(c["side"]) * 0.7, (112, 88, 54), 0.6)
        colour = sum(w[:, None] * a for w, a in ((stuffs["skin"], skin), (stuffs["fold"], skin), (stuffs["web"], web),
                                                (stuffs["eye"], eyes), (stuffs["drum"], drum),
                                                (stuffs["dark"], np.array((22.0, 20, 14))))) / sum(stuffs.values())[:, None]
        colour = colour * (1 + 0.08 * speck)[:, None]
        shade = 0.55 + 0.45 * soft(light, 0.1, 1.0)
        shade = shade + (1 - shade) * 0.6 * stuffs["eye"]
        pictures["frogskin%d.jpg" % (k + 1)] = picture(bake.fill(colour * shade[:, None]))
    # wet all over, the eyes glassy, drier on the belly
    rough = 0.42 + 0.14 * soft(speck, -0.3, 0.6) + 0.14 * belly
    rough = rough + (0.05 - rough) * stuffs["eye"]
    pictures = {"frogskin1.jpg": pictures["frogskin1.jpg"], "frog_normal.jpg": picture(bake.normals(N)),
                "frog_rough.jpg": dull(bake, rough), "frogskin2.jpg": pictures["frogskin2.jpg"]}
    # its other half
    names = len(original("frog").rest()[0])
    J, W = body.weights(low.P + (1e-4, 0, 0), names, 0.6)
    pair = np.arange(names)
    for a, b in (F_CHEST, F_ARM, F_FORE, F_HAND, F_HIP, F_THIGH, F_SHIN, F_FOOT):
        pair[a], pair[b] = b, a
    F = low.F
    flip = np.array((-1, 1, 1))
    low.F = np.concatenate([F, F[:, ::-1] + len(low.P)])
    low.P, low.N, low.T = (np.concatenate([a, a * flip]) for a in (low.P, low.N, low.T))
    low.uv, low.w = np.concatenate([low.uv, low.uv]), np.concatenate([low.w, -low.w])
    J, W = np.concatenate([J, pair[J]]), np.concatenate([W, W])
    pictures["frogskin2.jpg"].save(os.path.join(folder("frog"), "frogskin2.jpg"), quality=92, subsampling=0)
    save("frog", low, J, W, {f: pictures[f] for f in ("frogskin1.jpg", "frog_normal.jpg", "frog_rough.jpg")})


METAL = 0.6  # steel is this much a metal: all of one would be black where there is no sky for it to show


MAKERS = {"darkling": darkling, "frog": frog, "golem": golem, "soldier": soldier, "lifeboat": lifeboat, "rocka": rocka}


def check():
    bad = 0
    for name, path in PATHS.items():
        was, now = original(name), Glb(open(os.path.join(ROOT, path), "rb").read())
        made = gait.made() if name == "soldier" else {}  # his walk and run are gait.py's
        same = was.json["nodes"] == now.json["nodes"] and len(was.json.get("animations", [])) == len(now.json.get("animations", []))
        same = same and gait.same(now, made)
        same = same and was.json["skins"][0]["joints"] == now.json["skins"][0]["joints"] and np.array_equal(
            was.read(was.json["skins"][0]["inverseBindMatrices"]), now.read(now.json["skins"][0]["inverseBindMatrices"]))
        for a, b in zip(was.json.get("animations", []), now.json.get("animations", [])):
            if a["name"] in made:
                same = same and a["name"] == b["name"]
                continue
            same = same and a["name"] == b["name"] and a["channels"] == b["channels"] and all(
                np.array_equal(was.read(s[k]), now.read(t[k])) for s, t in zip(a["samplers"], b["samplers"]) for k in ("input", "output"))
        if not same:
            print(name, "has other bones or animations than the original")
            bad = 1
    if not bad:
        print("the bones and animations are the original models' (and the soldier's walk and run gait.py's)")
    return bad


if __name__ == "__main__":
    if sys.argv[1:] == ["--check"]:
        sys.exit(check())
    for name in sys.argv[1:] or MAKERS:
        MAKERS[name]()
