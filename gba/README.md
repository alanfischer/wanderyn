# Wanderyn on the Game Boy Advance

The game the fx-CG50 runs ([../cg50](../cg50/README.md)), on the GBA: the same code
([../native](../native/README.md)'s `game.cpp`), on the GBA's side of `platform.h`
(`src/platform_gba.cpp`). It starts on the island at the lifeboat, as the Godot game does; Bob,
Jeff and Fred play their part of the story there, and at the island's north end, down the hole at
the foot of the stone tower, the story takes the player into the cathedral. Walk (pmove's
movement, hop::lite's collision against the maps' hulls and the island's ground) or fly.

The soldiers and the props aren't drawn yet: the story plays out with the soldiers unseen, their
lines as captions ("BOB: LINE 2"). See "Sprites" below.

![The check in mGBA: the island from the lifeboat, running, flying and looking down, placed by the hole by the tower and dropping down it, then the cathedral's corridor](docs/check.png)

## Status

| | |
|---|---|
| The ROM (`make`) | `build/wanderyn.gba`, 2.4 MB: the code, the island (1.9 MB, with the margin of sea its ARM ground loop reads into), the cathedral and their hulls |
| In mGBA (`make check`) | Runs the calculator simulator's script, from the lifeboat into the cathedral and along its corridor. The story takes the player into the cathedral at frame 142, the same frame as on the calculator's simulator, and the walk's hash on each map is the PC's and the calculator's: island `130b63f37eafcd12`, cathedral `eb31e322b54f5728` |
| Frame rate | In mGBA, at the island's start in the HALF view, about 12 fps (66 ms to render); see [ISLAND.md](ISLAND.md) and [WALK.md](WALK.md) for the island and the walk across many positions. The HUD shows the frame rate, R (the render's ms) and T (a player tick's ms) |
| On a GBA | Not yet run on hardware |

## Build and run

Needs `arm-none-eabi-gcc` with its C++ headers (devkitARM's, or a distribution's:
`gcc-arm-none-eabi` and `libstdc++-arm-none-eabi-newlib` on Debian and Ubuntu), Python 3 with
numpy and Pillow, a host C++ compiler, and the git submodules (`git submodule update --init
--recursive`). `make check` also needs libmgba with its headers (`libmgba-dev`).

```sh
cd gba
make          # build/wanderyn.gba
make check    # its scripted twin in mGBA, headless: build/check.png, and the checks below
make shots    # each map's cameras rendered on the PC: build/shots.png, build/island_shots.png
```

`make check` builds `build/check.gba`, the same ROM with its keys from a script and a clock that
moves 1/30 s a frame (`src/check_gba.h`): the calculator simulator's script and clock
(`cg50/sim/main.cpp`), on the GBA's buttons, so the game plays out the same. `tools/mgba_run.c`
runs it in libmgba and saves the frames it marks. It checks that the walk's hash on each map, which
the ROM logs, is the PC's (`../native/pc/walk_hash.cpp`), and that the story took the player into
the cathedral.

**On a real GBA or Game Boy Micro**, the header needs the Nintendo logo, which the hardware
checks. The Makefile runs devkitPro's `gbafix` when it is on `PATH`; otherwise the ROM only boots
in emulators. Copy `build/wanderyn.gba` to the flash cart.

## Controls

| Input | Walking | Flying |
|---|---|---|
| D-pad up / down | forward / back (running) | forward / back |
| D-pad left / right | turn | turn |
| L / R | strafe | strafe |
| A | jump | rise |
| B (held) | walk, not run | sink |
| Select + up / down | look up / down | look up / down |
| Select + L / R | the view: HALF, BAR, FULL | the same |
| Select + A | stand at the map's next camera | fly to it |
| Start | fly from here | walk from here (from the map's start if you're in a wall) |

The views are the renderer's three: HALF (120 × 80, each row shown twice: the default, the one
that keeps the island at 15 fps or more almost everywhere), BAR (120 × 128, a 32-row bar below)
and FULL (120 × 160).

## Sprites

The game hands its sprites to the platform each frame (`present`), the farthest first, as on the
calculator. The calculator draws them in software over its 16-bit screen. The GBA can't do it the
same way: mode 4's pixels are indices into the map's 256-colour palette, and the map uses all of
it, so there is no room for the sprites' own colours, and no blending for the fog or the fires.
There are two ways on:

- **In software, in mode 4**: each sheet's colours matched to the map's palette when it is built,
  faded into the fog with the renderer's own light tables, the fires' added light dropped or
  approximated. Drawn at the renderer's 120 columns. Costs frame time the island doesn't have
  much of.
- **With the GBA's sprite hardware (OBJ)**: its own 256 colours, as 16 palettes of 16, which
  suits `sprites.py`'s 15 colours a sheet; scaled by the hardware, and blended for the fires. But
  mode 4 leaves 16 KB of sprite memory, so each frame's pictures are copied in from the cartridge,
  and only 16 sheets can be in the palettes at once.

Either way, nothing hides a sprite behind a wall yet. The calculator's depth buffer (120 × 160,
38 KB) would just fit in what EWRAM has left (39 KB; HALF's 80 rows need half of it), but the
depth is written by the renderer's span and ground loops, which on the GBA are ARM assembly in
IWRAM, with 44 bytes to spare. A sprite in a part of the map the camera can't see
(`renderer::point_leaf` and the map's PVS) could be skipped. When the sprites are drawn, the
resource pack goes into the cartridge beside the maps, read in place (`platform_gba.cpp`).

## Memory

IWRAM (32 KB) is the renderer's: its hot code and data, and a stack, with 44 bytes of its code and
data region to spare. Every other variable, the game's, the walk's and the libraries', is in EWRAM
(`src/gba.ld`): about 218 KB of its 256 KB, 80 KB of it for the textures, which are copied there
when a map loads if they fit (the cathedral's and the island's do). The maps are read in place from
the cartridge.

## Files

The game, the renderer, the ground, the HUD, the walk, the story, the map converters and the PC
renderer are shared with the fx-CG50 port and live in [../native](../native/README.md). What is
here is the GBA's own:

| Path | What |
|---|---|
| `src/platform_gba.cpp` | the GBA's side of `platform.h` (mode 4's pages and palette, the views, the buttons, the clock, the texture RAM), and `main()` |
| `src/check_gba.h` | the check's script, clock and walk hashes (`make check`) |
| `src/gamedata.S` | the maps and their hulls, in the cartridge |
| `src/crt0.s`, `gba.ld`, `gba.h` | start-up, memory map, registers, timers, mGBA's log and the stack check |
| `src/span_arm.s` | the perspective span in ARM (the C in `render.cpp` draws the same, on the PC) |
| `src/ground_arm.s` | the island's ground columns in ARM: see [ISLAND.md](ISLAND.md) |
| `src/fixed16_gba.*`, `fixed16_sqrt.h` | hop's fixed-point divide (and square root and multiply) in ARM, in IWRAM, the same bits as hop's own |
| `tools/mgba_run.c` | runs a ROM in libmgba: prints its log, saves the frames it marks |
| `tools/gbaheader.py` | header title and checksum, for emulators |
| `.clang-format` | hop's, unchanged |

How the pieces were built and measured, with the benchmark ROMs since removed for this one:
the renderer in [RENDERER.md](RENDERER.md), the island's ground in [ISLAND.md](ISLAND.md), the
hull trace in [TRACE.md](TRACE.md), hop on the ARM7 in [PHYSICS.md](PHYSICS.md), and the walk in
[WALK.md](WALK.md).

Style: the C++ follows [hop](https://github.com/alanfischer/hop)'s conventions: lowercase names
for types, constants and enumerators (with a shared prefix, as `prof_span`), `static_cast` and
`reinterpret_cast` rather than C casts, and hop's `.clang-format` (tabs, `T * p`, 120 columns, no
blocks on one line). Macros stay upper case. The fixed-point values are plain `int32_t` with their
format in a comment, as in hop's own hot code (`.raw`). That `.clang-format` needs clang-format 20
or newer (`pip install clang-format` has one); Ubuntu 24.04's 18 rejects it.

## Next steps

1. **Run it on a GBA or a Micro**, for the real frame rate.
2. **The sprites**: software or hardware (above).
3. **Sound**: the GBA has it, unlike the calculator. The story's `say` and `play` commands already
   name the line and the music; the GBA could play the recordings rather than show captions.
4. **The rest of the game** goes into `native/src/game.cpp`, for both builds at once.
