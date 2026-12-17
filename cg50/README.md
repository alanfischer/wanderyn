# Wanderyn on the Casio fx-CG50: the cathedral demo

A first step from the GBA port ([../gba](../gba/README.md)) to the fx-CG50 (Graph 90+E): the GBA
spike's software renderer, unchanged, in the cathedral on the calculator's colour screen, and
the GBA walk's player in it: pmove's movement with hop::lite collision against the map's BSP
hulls, so you run, jump, climb stairs and slide along walls. F4 switches to flying through
walls. The renderer's 120-column frame is scaled up to fill most of the 396 × 224 display.

![The demo on the PC simulator: walking up a corridor and stopping at a wall, flying out over the map, the three views, and walking again from the start](docs/sim.png)

## Status

| | |
|---|---|
| Code | `src/demo.cpp` (walk and flight, views, scaling, HUD), `src/walk.cpp` (the player: pmove, hop::lite, the hulls), `src/platform_gint.cpp` (gint), `CMakeLists.txt` (fxSDK) |
| PC simulator (`make sim`) | Runs: the frames above. Its walk check prints the GBA walk's `WALK_HASH` for the cathedral, `eb31e322b54f5728`, the same as `gba/`'s `walk_host` |
| Big-endian check (`make sim-be`) | Passes: the demo on a big-endian CPU (PowerPC under qemu), with the blobs the calculator gets, draws the PC's frames pixel for pixel and walks the same 1200 ticks bit for bit |
| SH4 build (`fxsdk build-cg`) | Builds with no warnings: GCC 13.2, gint 2.11. A 347,096-byte add-in, using 193,072 bytes of static RAM |
| On a calculator | The flying demo runs (first version). The walk is built and checked, not yet run on one |

The renderer and the hull trace are integer only and read their blobs in place, so what they
need of a new CPU is the blobs in that CPU's byte order. The SH4 runs add-ins **big-endian**; the
GBA and the PC are little-endian. `gba/tools/convert.py --big-endian` and
`gba/tools/convert_hulls.py --big-endian` write them for it, and `make sim-be` is the check that
nothing depends on byte order: the frames and the walk match bit for bit.

## Why the fxSDK and gint

Two toolchains build fx-CG50 add-ins: Lephenixnoir's **fxSDK with the gint kernel**, and the
older **PrizmSDK with libfxcg**. This uses gint:

- **The whole screen, fast.** gint drives the display itself: 396 × 224, with `dupdate()` sending
  the VRAM by DMA. libfxcg draws through the OS: 384 × 216, and a slower copy to the screen.
- **More RAM.** gint's link script gives an add-in 491 KB of static RAM, and malloc beyond
  that. libfxcg's link script assumes 64 KB. The demo alone needs about 190 KB.
- **Keys and timers for a game.** `keydown()` for held keys, a TMU-backed microsecond clock
  (`prof_*`), and overclock levels (F4 is 232 MHz) when the full port needs them.
- **C++ is supported.** `sh-elf-gcc` builds C++20 and, once fxlibc is installed, libstdc++.
  hop and pmove use its headers (`<cstdint>`, `<cmath>`, `<type_traits>`); with no exceptions or
  RTTI, as on the GBA, none of its code ends up in the add-in.
- **It's what the community uses now**, so help on Planet Casio applies directly.

## Build

On Linux, macOS or WSL, install the fxSDK, the compiler and gint with GiteaPC (the fxSDK's own
installer; it builds `sh-elf-gcc` from source, which takes a while the first time):

```sh
# GiteaPC first (see https://git.planet-casio.com/Lephenixnoir/GiteaPC), then:
giteapc install Lephenixnoir/fxsdk Lephenixnoir/sh-elf-binutils Lephenixnoir/sh-elf-gcc
giteapc install Lephenixnoir/OpenLibm Vhex-Kernel-Core/fxlibc Lephenixnoir/gint
```

`sh-elf-gcc` builds libstdc++ only once fxlibc is in, which is why the second line comes
after it: if `sh-elf-g++` can't find `<cstdint>`, run `giteapc install Lephenixnoir/sh-elf-gcc`
again.

Then, with python3, numpy and Pillow (`pip install numpy pillow`), and the git submodules (hop,
hop-godot and pmove-godot, under `extern/`):

```sh
git submodule update --init --recursive
cd cg50
fxsdk build-cg     # -> cg50/Wanderyn.g3a  (or: make g3a)
```

The build converts the cathedral and its hulls with `--big-endian`, generates the renderer's
tables, and links both blobs into the add-in, where they are read in place.

PC side, no calculator toolchain needed:

```sh
make sim       # the demo on the PC, a scripted walk and flight: build/sim/*.ppm, build/sim.png,
               # and the walk's WALK_HASH
make sim-be    # the same big-endian under qemu-ppc, checked against make sim
```

## Install on the calculator

1. Connect the fx-CG50 to the computer with its USB cable.
2. On the calculator, pick **USB Flash** (or press F1) on the "Select Connection Mode" screen.
3. It appears as a USB drive. Copy `Wanderyn.g3a` to the drive's top folder.
4. Eject the drive on the computer, then unplug the cable.
5. Press **MENU**: Wanderyn is a new icon at the end of the main menu.

## Controls

| Key | Walking (the default) | Flying |
|---|---|---|
| Up / Down | forward / back (running) | forward / back |
| Left / Right | turn | turn |
| SHIFT + Up / Down | look up / down | look up / down |
| 4 / 6 | strafe | strafe |
| 8 | jump | rise |
| 2 | | sink |
| ALPHA (held) | walk, not run | |
| F4 | fly from here | walk from here (from the start if you're in a wall or outside the map) |
| F1 / F2 / F3 | view: BIG, GBA, FAST | the same |
| EXE | stand at the next camera on a tour of the cathedral | fly to it |
| MENU | the calculator's main menu (Wanderyn carries on when you come back) | |
| EXIT | quit | |

The walk is the GBA walk's player (`gba/src/walk_main.cpp`), Wanderyn's numbers: run 10 m/s,
walk 5, jump 6, gravity 1.5 g, 40 map units to the metre. It ticks 20 times a second, as on the
GBA, and the camera is drawn between the last two ticks, so the frame rate isn't tied to the
tick rate.

The top line shows frames a second, then R: the renderer's milliseconds a frame, and, walking,
T: the milliseconds a player tick takes, then the view and the mode. Those are the real numbers
for this CPU.

## The views

The renderer draws 120 columns. Each view keeps pixels square: its horizontal focal length is 60
columns, so its vertical focal length is 60 × (screen pixels per column) / (screen pixels per row),
and 240 over that must be a whole even number (the renderer's `ky`), which leaves 120 or 60.

| View | Rendered | On screen | Pixels drawn |
|---|---|---|---|
| BIG (F1, the default) | 120 × 148, focal 120 | 360 × 222: 3 wide, rows 1.5 tall | 17,760 |
| GBA (F2) | 120 × 160, focal 120 | 240 × 160: the GBA's full view, pixel for pixel | 19,200 |
| FAST (F3) | 120 × 74, focal 60 | 360 × 222 in 3 × 3 blocks | 8,880 |

## Memory

From the SH4 build: 318,420 bytes in the add-in (about 96 KB of code, the cathedral's
175,088-byte blob and its 46,716 bytes of hulls, both read in place), and 193,072 bytes of static
RAM (the renderer's buffers, the 38 KB frame, the walk's few KB), of gint's 491 KB.

## Files

| Path | What |
|---|---|
| `src/demo.cpp`, `demo.h` | the demo: walk and flight, views, scaling onto the screen, HUD |
| `src/walk.cpp`, `walk.h` | the player: pmove's move through a hop::lite world on the map's hulls (the GBA walk's, via `gba/src/lite_world.h`, `hull_blob.h`, `walk_script.h`) |
| `src/platform.h` | what the demo needs of a platform: screen, keys, clock |
| `src/platform_gint.cpp` | the calculator's, on gint; `main()` |
| `src/mapdata.S.in` | the blobs in the add-in (CMake fills in their paths) |
| `sim/main.cpp` | the PC's: a scripted walk and flight, frames to PPM, the walk's hash |
| `CMakeLists.txt` | the fxSDK build |
| `Makefile` | the simulator, the big-endian check, `make g3a` |
| `assets-cg/` | the menu icons, 92 × 64, from a render of the nave |
| `PLAN.md` | from this demo to the full port, and Wizard Wars |
