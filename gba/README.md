# Wanderyn on the Game Boy Advance

The game the fx-CG50 runs ([../cg50](../cg50/README.md)), on the GBA: the same code
([../native](../native/README.md)'s `game.cpp`), on the GBA's side of `platform.h`
(`src/platform_gba.cpp`). It starts on the island at the lifeboat, as the Godot game does; Bob,
Jeff and Fred play their part of the story there, and at the island's north end, down the hole at
the foot of the stone tower, the story takes the player into the cathedral. Walk (pmove's
movement, hop::lite's collision against the maps' hulls and the island's ground) or fly.

The soldiers and the props are the GBA's hardware sprites (OBJ), scaled by the hardware, with
their lines as captions ("BOB: LINE 2"). See "Sprites" below.

![The story in mGBA: Bob at his table, then running off, Jeff and Fred by the campfire taking turns, and Jeff close by](docs/story.png)

## Status

| | |
|---|---|
| The ROM (`make`) | `build/wanderyn.gba`, 4.0 MB: the code, the island (1.9 MB, with the margin of sea its ARM ground loop reads into), the cathedral, their hulls, and the sprites (1.6 MB, 1.3 MB of it the three soldiers) |
| In mGBA (`make check`) | Runs the calculator simulator's three scripts. The walk: from the lifeboat into the cathedral and along its corridor; the story takes the player into the cathedral at frame 142, the same frame as on the simulator, and the walk's hash on each map is the PC's and the calculator's: island `130b63f37eafcd12`, cathedral `eb31e322b54f5728`. The story: watched from where the soldiers are, it takes the simulator's steps at the simulator's frames. The props: each kind on each map, from four sides |
| Frame rate | In mGBA, at the island's start in the HALF view, about 12 fps (66 ms to render); see [ISLAND.md](ISLAND.md) and [WALK.md](WALK.md) for the island and the walk across many positions. The HUD shows the frame rate, R (the render's ms) and T (a player tick's ms). Working out the sprites' OBJs takes 3 ms a frame on average over the check, 9 ms at most |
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
moves 1/30 s a frame (`src/check_gba.h`): the calculator simulator's scripts and clock
(`cg50/sim/main.cpp`: the walk, the story and the props, one after the other), on the GBA's
buttons, so the game plays out the same. `tools/mgba_run.c` runs it in libmgba and saves the frames
it marks: `build/check.png` (the walk), `build/story.png` and `build/props.png`. It checks that the
walk's hash on each map, which the ROM logs, is the PC's (`../native/pc/walk_hash.cpp`), that the
story took the player into the cathedral, and that the story's steps are the simulator's
(`tools/story_steps.txt`, the lines `cg50_sim ... story` prints). The ROM logs how long the
sprites took too.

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
it. So each sprite is the GBA's hardware sprites, OBJs (`src/sprites_gba.h`), which have their own
256 colours as 16 palettes of 16: `sprites.py`'s 15 colours a sheet.

- **Sizes.** `sprites.py --gba` packs each frame at a few sizes, 120, 64, 32, 16 and 8 pixels a
  cell (none much bigger than the cell), as 4bpp tiles; a size over 64 pixels is cut into OBJs of
  up to 64 that overlap by two pixels, so no seam shows. The size nearest the sprite's on the
  screen is drawn, as affine OBJs that the hardware scales the rest of the way (up to twice).
- **Placing.** Where a sprite goes is `sprites::place`, the same projection the calculator draws
  with.
- **Sharing the hardware.** Mode 4 leaves 16 KB of OBJ tiles (512), so each frame's tiles are
  copied in from the cartridge by DMA in the vertical blank, with the OAM and the palettes. 128
  OBJs, 16 palettes, 32 scalings: the nearest sprites get them first, and the far ones make do
  (a smaller size, a palette at a nearby fog level, a nearby scaling) or are left out.
- **Fog and fires.** A sheet's palette is faded toward the map's fog colour (the fires' toward
  black), at 1/8 steps. Fires are semi-transparent OBJs, blended 16/16 so that their light adds to
  what is behind them.
- **The view.** Window 0 keeps the OBJs off the BAR view's status bar.

What the calculator does and the GBA doesn't: **nothing hides a sprite behind a wall**. An OBJ is
composed over the whole frame by the hardware after the frame is drawn, so the walls in front of a
sprite can't be drawn over it. A sprite in a part of the map the camera can't see (the map's PVS:
`renderer::leaf_in_view`) is left out, which leaves out most of what is in another room, but one
behind a wall in a room the camera sees into shows through it. The HUD's text is under the OBJs
too. Ways on, in "Next steps" below.

![The props in mGBA, each kind on each map from four sides: the island's sword, tall torch, lifeboat, oar, candle (Bob's), book and torch, then the cathedral's torch, tall torch and crossbow](docs/props.png)

## Memory

IWRAM (32 KB) is the renderer's: its hot code and data, and a stack, with 44 bytes of its code and
data region to spare. Every other variable, the game's, the walk's and the libraries', is in EWRAM
(`src/gba.ld`): about 225 KB of its 256 KB (31 KB free), 80 KB of it for the textures, which are copied there
when a map loads if they fit (the cathedral's and the island's do). The maps are read in place from
the cartridge.

## Files

The game, the renderer, the ground, the HUD, the walk, the story, the map converters and the PC
renderer are shared with the fx-CG50 port and live in [../native](../native/README.md). What is
here is the GBA's own:

| Path | What |
|---|---|
| `src/platform_gba.cpp` | the GBA's side of `platform.h` (mode 4's pages and palette, the views, the buttons, the clock, the texture RAM, the resource pack), and `main()` |
| `src/sprites_gba.*` | the sprites as OBJs |
| `src/check_gba.h` | the check's scripts, clock and walk hashes (`make check`) |
| `src/gamedata.S` | the maps, their hulls and the resource pack with the sprites, in the cartridge |
| `src/crt0.s`, `gba.ld`, `gba.h` | start-up, memory map, registers, timers, mGBA's log and the stack check |
| `src/span_arm.s` | the perspective span in ARM (the C in `render.cpp` draws the same, on the PC) |
| `src/ground_arm.s` | the island's ground columns in ARM: see [ISLAND.md](ISLAND.md) |
| `src/fixed16_gba.*`, `fixed16_sqrt.h` | hop's fixed-point divide (and square root and multiply) in ARM, in IWRAM, the same bits as hop's own |
| `tools/mgba_run.c` | runs a ROM in libmgba: prints its log, saves the frames it marks |
| `tools/story_steps.txt` | the story's steps in the simulator's run, for the check |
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
2. **Hiding sprites behind walls.** The renderer walks the map front to back and keeps, for each
   row, the runs nothing has covered yet. When the walk reaches a sprite's leaf, those runs are
   the parts of the sprite nothing nearer hides. They could cut holes in the sprite's tiles in
   VRAM, or the sprite could be drawn in software then, matched to the map's palette. Either needs
   a hook in the renderer's walk, whose code is in IWRAM with 44 bytes to spare.
3. **Sound**: the GBA has it, unlike the calculator. The story's `say` and `play` commands already
   name the line and the music; the GBA could play the recordings rather than show captions.
4. **The rest of the game** goes into `native/src/game.cpp`, for both builds at once.
