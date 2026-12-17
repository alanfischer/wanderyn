# Wanderyn on the Casio fx-CG50: the cathedral demo

A first step from the GBA port ([../gba](../gba/README.md)) to the fx-CG50 (Graph 90+E): the GBA
spike's software renderer, unchanged, flying through the cathedral on the calculator's colour
screen. Its 120-column frame is scaled up to fill most of the 396 × 224 display.

![The demo on the PC simulator: the nave, the three views, the camera tour](docs/sim.png)

## Status

| | |
|---|---|
| Code | `src/demo.cpp` (flight, views, scaling, HUD), `src/platform_gint.cpp` (gint), `CMakeLists.txt` (fxSDK) |
| PC simulator (`make sim`) | Runs: the frames above |
| Big-endian check (`make sim-be`) | Passes: the demo on a big-endian CPU (PowerPC under qemu), with the blob the calculator gets, draws the PC's frames pixel for pixel |
| gint calls | Checked against gint's headers (a host syntax check), not yet compiled with sh-elf-gcc |
| `.g3a` | **Not built yet**, and so not yet run on a calculator |

The renderer is integer only and reads the map blob in place, so what it needs of a new CPU is
the blob in that CPU's byte order. The SH4 runs add-ins **big-endian**; the GBA and the PC are
little-endian. `gba/tools/convert.py --big-endian` writes the blob for it, and `make sim-be` is
the check that nothing in the renderer depends on byte order: the frames match bit for bit.

## Why the fxSDK and gint

Two toolchains build fx-CG50 add-ins: Lephenixnoir's **fxSDK with the gint kernel**, and the
older **PrizmSDK with libfxcg**. This uses gint:

- **The whole screen, fast.** gint drives the display itself: 396 × 224, with `dupdate()` sending
  the VRAM by DMA. libfxcg draws through the OS: 384 × 216, and a slower copy to the screen.
- **More RAM.** gint's link script gives an add-in 491 KB of static RAM, and malloc beyond
  that. libfxcg's link script assumes 64 KB. The demo alone needs about 190 KB.
- **Keys and timers for a game.** `keydown()` for held keys, a TMU-backed microsecond clock
  (`prof_*`), and overclock levels (F4 is 232 MHz) when the full port needs them.
- **C++ is supported.** `sh-elf-gcc` builds C++20; with no exceptions or RTTI, as on the GBA,
  nothing here needs libstdc++.
- **It's what the community uses now**, so help on Planet Casio applies directly.

## Build

On Linux, macOS or WSL, install the fxSDK, the compiler and gint with GiteaPC (the fxSDK's own
installer; it builds `sh-elf-gcc` from source, which takes a while the first time):

```sh
# GiteaPC first (see https://git.planet-casio.com/Lephenixnoir/GiteaPC), then:
giteapc install Lephenixnoir/fxsdk Lephenixnoir/sh-elf-binutils Lephenixnoir/sh-elf-gcc
giteapc install Lephenixnoir/OpenLibm Vhex-Kernel-Core/fxlibc Lephenixnoir/gint
```

Then, with python3, numpy and Pillow (`pip install numpy pillow`):

```sh
cd cg50
fxsdk build-cg     # -> build-cg/Wanderyn.g3a  (or: make g3a)
```

The build converts the cathedral with `--big-endian`, generates the renderer's tables, and links
the blob into the add-in, where it is read in place.

PC side, no calculator toolchain needed:

```sh
make sim       # the demo on the PC, a scripted flight: build/sim/*.ppm and build/sim.png
make sim-be    # the same big-endian under qemu-ppc, checked against make sim
```

## Install on the calculator

1. Connect the fx-CG50 to the computer with its USB cable.
2. On the calculator, pick **USB Flash** (or press F1) on the "Select Connection Mode" screen.
3. It appears as a USB drive. Copy `Wanderyn.g3a` to the drive's top folder.
4. Eject the drive on the computer, then unplug the cable.
5. Press **MENU**: Wanderyn is a new icon at the end of the main menu.

## Controls

| Key | |
|---|---|
| Up / Down | forward / back |
| Left / Right | turn |
| SHIFT + Up / Down | look up / down |
| 4 / 6 | strafe |
| 8 / 2 | rise / sink |
| F1 / F2 / F3 | view: BIG, GBA, FAST |
| EXE | jump to the next camera on a tour of the cathedral |
| MENU | the calculator's main menu (Wanderyn carries on when you come back) |
| EXIT | quit |

The top line shows frames a second, the renderer's milliseconds a frame and the view. Those are
the first real numbers for this CPU.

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

From a 32-bit build of the same code: about 40 KB of code, and 190 KB of RAM (the renderer's
150 KB of buffers, the 38 KB frame). The cathedral's blob is 175 KB, read in place from the
add-in. The add-in comes to about 250 KB.

## Files

| Path | What |
|---|---|
| `src/demo.cpp`, `demo.h` | the demo: flight (the GBA ROM's), views, scaling onto the screen, HUD |
| `src/platform.h` | what the demo needs of a platform: screen, keys, clock |
| `src/platform_gint.cpp` | the calculator's, on gint; `main()` |
| `src/mapdata.S.in` | the blob in the add-in (CMake fills in its path) |
| `sim/main.cpp` | the PC's: a scripted flight, frames to PPM |
| `CMakeLists.txt` | the fxSDK build |
| `Makefile` | the simulator, the big-endian check, `make g3a` |
| `assets-cg/` | the menu icons, 92 × 64, from a render of the nave |
| `PLAN.md` | from this demo to the full port, and Wizard Wars |
