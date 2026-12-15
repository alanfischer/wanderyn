#!/usr/bin/env python3
"""A GIF of walking a straight line through a map, at the frame rate the GBA would show it.

    path_gif.py path PATH.txt X0 Y0 X1 Y1 Z YAW [--step 2]
    path_gif.py time MAP.bin PATH.txt CYCLES.json
    path_gif.py gif OUT.gif PATH.txt LABEL=FRAMES.raw:CYCLES.json [...] [--speed 200] [--view half]

`path` writes a camera every STEP units from (X0, Y0) to (X1, Y1), at height Z (the eye), facing
YAW (1024 to a turn).

`time` renders each of them in mGBA, 64 at a time, and saves the cycles each took per view. It
swaps each batch of cameras into build/cathedral.bin for the benchmark ROM, and puts the blob
back after. MAP.bin must be a blob as convert.py writes it, with room for 64 cameras.

`gif` replays the walk at SPEED units a second. Each frame shows where the player was when it
began, and stays up from the vertical blank after it is drawn until the next frame's: a whole
number of blanks (280,896 cycles each), as the ROM page-flips. Event times are rounded to 1/30 s,
so no GIF delay is under 3 centiseconds. One side for each LABEL, side by side. FRAMES.raw comes
from build/path_render with the same view's rows and focal length (half: 80 60, bar: 128 120,
full: 160 120).

The ww_2fort bridge, with fog against without (build/path_render: `make build/path_render`):

    tools/path_gif.py path build/bridge.txt 32 -450 32 450 0 256
    tools/path_gif.py time build/ww_2fort.bin build/bridge.txt build/bridge_fog.json
    build/path_render build/ww_2fort.bin build/bridge.txt build/bridge_fog.raw 80 60
    (the same for a blob converted without --fog)
    tools/path_gif.py gif build/bridge.gif build/bridge.txt \\
        "No fog=build/bridge_nofog.raw:build/bridge_nofog.json" \\
        "Fog 400-800=build/bridge_fog.raw:build/bridge_fog.json"

The renderer is the same code on both, so the PC's frames are the GBA's pixels. The timings are
the renderer's alone: the walk ROM's player move adds about 40,000 cycles a frame.
"""

import argparse
import json
import math
import os
import struct
import subprocess
import sys

import numpy as np
from PIL import Image, ImageDraw

GBA = os.path.dirname(os.path.dirname(os.path.abspath(__file__)))
VBLANK = 280896  # cycles from one vertical blank to the next
HZ = 16777216 / VBLANK
VIEWS = {"full": ("full_120x160", 160), "bar": ("bar_120x128", 128), "half": ("half_120x80", 80)}


def read_path(fn):
    return [l.split() for l in open(fn) if l.strip()]


def cmd_path(a):
    n = max(1, round(math.hypot(a.x1 - a.x0, a.y1 - a.y0) / a.step))
    with open(a.out, "w") as f:
        for i in range(n + 1):
            t = i / n
            f.write(f"{a.x0 + (a.x1 - a.x0) * t:g} {a.y0 + (a.y1 - a.y0) * t:g} {a.z:g} {a.yaw} 0\n")
    print(f"{a.out}: {n + 1} cameras")


def cmd_time(a):
    path = read_path(a.path)
    base = bytearray(open(a.map, "rb").read())
    cams = 8 + 12 * 8  # the header's camera section: offset, count
    off, count = struct.unpack_from("<II", base, cams)
    if count < 64:
        sys.exit(f"{a.map} has room for {count} cameras; 64 wanted (a blob as convert.py writes it)")
    target = os.path.join(GBA, "build", "cathedral.bin")
    keep = open(target, "rb").read()
    res = {}
    try:
        for s in range(0, len(path), 64):
            b = bytearray(base)
            chunk = path[s:s + 64]
            for i, (x, y, z, yaw, pitch) in enumerate(chunk):
                struct.pack_into("<3ihh", b, off + 16 * i, round(float(x) * 65536), round(float(y) * 65536),
                                 round(float(z) * 65536), int(yaw), int(pitch))
            struct.pack_into("<II", b, cams, off, len(chunk))
            open(target, "wb").write(b)
            subprocess.run(["make", "-C", GBA, "build/wanderyn.gba", "build/mgba_bench"], check=True,
                           stdout=subprocess.DEVNULL)
            out = subprocess.run([os.path.join(GBA, "build", "mgba_bench"), os.path.join(GBA, "build", "wanderyn.gba"),
                                  os.path.join(GBA, "build", "mgba_shots")],
                                 capture_output=True, text=True, check=True).stdout
            view = None
            for line in out.splitlines():
                w = line.split()
                if w[:1] == ["VIEW"]:
                    view = w[1]
                elif view and len(w) > 5 and w[0].isdigit():
                    res.setdefault(view, {})[s + int(w[0])] = int(w[1])
            print(f"cameras {s} to {s + len(chunk) - 1}", file=sys.stderr)
    finally:
        open(target, "wb").write(keep)
        subprocess.run(["make", "-C", GBA, "build/wanderyn.gba"], stdout=subprocess.DEVNULL)
    json.dump({v: [d[i] for i in range(len(path))] for v, d in res.items()}, open(a.out, "w"))
    print(f"{a.out}: {len(path)} cameras, {len(res)} views")


def load_frames(fn, rows):
    b = open(fn, "rb").read()
    pal = np.frombuffer(b[-512:], np.uint16)
    rgb = np.stack([pal & 31, (pal >> 5) & 31, (pal >> 10) & 31], 1).astype(np.uint8)
    rgb = (rgb << 3) | (rgb >> 2)  # BGR555 to 8 bits, as mGBA shows it
    return np.frombuffer(b[:-512], np.uint8).reshape(-1, rows, 120), rgb


def walk(cycles, n, length, speed):
    """The frames the GBA shows: (the blank it appears at, camera index). And the walk's end."""
    shown, t = [], 0
    while True:
        i = round(speed * t / HZ / length * (n - 1))
        if i >= n:
            return shown, t
        t += math.ceil(cycles[i] / VBLANK)
        shown.append((t, i))


def cmd_gif(a):
    path = read_path(a.path)
    p0, p1 = path[0], path[-1]
    length = math.hypot(float(p1[0]) - float(p0[0]), float(p1[1]) - float(p0[1]))
    view, rows = VIEWS[a.view]
    sides = []
    for spec in a.sides:
        label, files = spec.split("=", 1)
        raw, cyc = files.split(":")
        frames, rgb = load_frames(raw, rows)
        cycles = json.load(open(cyc))[view]
        if len(frames) != len(path) or len(cycles) != len(path):
            sys.exit(f"{spec}: {len(frames)} frames and {len(cycles)} timings for {len(path)} cameras")
        shown, end = walk(cycles, len(path), length, a.speed)
        fps = len(shown) / (end / HZ)
        sides.append(dict(frames=frames, rgb=rgb, shown=shown, end=end, label=f"{label}: {fps:.1f} fps"))
        print(f"{label}: {len(shown)} frames in {end / HZ:.2f} s, {fps:.2f} fps")

    def snap(t):  # to 1/30 s
        return (t + 1) // 2 * 2

    end = max(s["end"] for s in sides)
    times = sorted({0, snap(end)} | {snap(t) for s in sides for t, _ in s["shown"]})
    bar, gap = 18, 4
    images, delays, owed = [], [], 0.0
    for t0, t1 in zip(times, times[1:]):
        panes = []
        for s in sides:
            i = 0
            for t, k in s["shown"]:
                if snap(t) > t0:
                    break
                i = k
            # Shown as on the GBA: 240 wide, and the view's rows stretched to 160.
            pic = s["rgb"][s["frames"][i]].repeat(2, 1).repeat(160 // rows, 0)
            pane = Image.fromarray(np.pad(pic, ((bar, 0), (0, gap), (0, 0))))
            d = ImageDraw.Draw(pane)
            d.fontmode = "1"  # no anti-aliasing: black and white are the map palette's own
            d.text((4, 4), s["label"], fill=(255, 255, 255))
            panes.append(np.asarray(pane))
        frame = np.concatenate(panes, 1)[:, :-gap]
        images.append(Image.fromarray(frame).resize((frame.shape[1] * a.scale, frame.shape[0] * a.scale),
                                                    Image.NEAREST))
        owed += (t1 - t0) / HZ * 1000
        ms = round(owed / 10) * 10
        owed -= ms
        delays.append(max(ms, 20))
    colours = np.unique(np.concatenate([np.asarray(i).reshape(-1, 3) for i in images]), axis=0)
    if len(colours) <= 256:  # exact
        pal = Image.new("P", (1, 1))
        flat = np.zeros((256, 3), np.uint8)
        flat[:len(colours)] = colours
        pal.putpalette(flat.reshape(-1).tolist())
    else:  # two maps' palettes: the nearest 256
        pal = Image.fromarray(np.concatenate([np.asarray(i) for i in images[::4]])).quantize(
            256, dither=Image.Dither.NONE)
    frames = [i.quantize(palette=pal, dither=Image.Dither.NONE) for i in images]
    frames[0].save(a.out, save_all=True, append_images=frames[1:], duration=delays, loop=0, disposal=1)
    exact = "exact" if len(colours) <= 256 else f"{len(colours)} reduced to 256"
    print(f"{a.out}: {len(frames)} frames, {sum(delays) / 1000:.2f} s, colours {exact}")


def main():
    ap = argparse.ArgumentParser(description=__doc__.split("\n\n")[0])
    sub = ap.add_subparsers(dest="cmd", required=True)
    p = sub.add_parser("path")
    p.add_argument("out")
    for k in ("x0", "y0", "x1", "y1", "z"):
        p.add_argument(k, type=float)
    p.add_argument("yaw", type=int)
    p.add_argument("--step", type=float, default=2)
    t = sub.add_parser("time")
    t.add_argument("map")
    t.add_argument("path")
    t.add_argument("out")
    g = sub.add_parser("gif")
    g.add_argument("out")
    g.add_argument("path")
    g.add_argument("sides", nargs="+", metavar="LABEL=FRAMES.raw:CYCLES.json")
    g.add_argument("--speed", type=float, default=200, help="units a second (the player's walk)")
    g.add_argument("--view", choices=VIEWS, default="half")
    g.add_argument("--scale", type=int, default=2)
    a = ap.parse_args()
    {"path": cmd_path, "time": cmd_time, "gif": cmd_gif}[a.cmd](a)


if __name__ == "__main__":
    main()
