# Wanderyn on the Game Boy Advance

The game the fx-CG50 runs ([../cg50](../cg50/README.md)), on the GBA: the same code
([../native](../native/README.md)'s `game.cpp`), on the GBA's side of `platform.h`
(`../extern/lite-godot/gba/platform_gba.cpp`). It starts on the island at the lifeboat, as the Godot game does; Bob,
Jeff and Fred play their part of the story there, and at the island's north end, down the hole at
the foot of the stone tower, the story takes the player into the cathedral. Walk (pmove's
movement, hop::lite's collision against the maps' hulls and the island's ground) or fly.

The soldiers and the props are drawn in software into the frame, matched to the map's palette,
with the walls and hills in front hiding them, and their lines are shown as captions. The weapon
the player holds is drawn at the view's right end, as on the calculator, and swings through its
attack with each use. See "Sprites" below.

![The story in mGBA: Bob at his table, then running off, Jeff and Fred by the campfire taking turns, and Jeff close by](docs/story.png)

## Status

| | |
|---|---|
| The ROM (`make`) | `build/wanderyn.gba`, 13.5 MB: the code, the island (1.9 MB, with the margin of sea its ARM ground loop reads into and 80 KB of sky), the cathedral, their hulls, the sprites (386 KB, 281 KB of it the three soldiers), and the sound (10.5 MB: the four pieces of music, 10.1 MB, and the soldiers' lines) |
| In mGBA (`make check`) | Runs five of the calculator simulator's scripts. The walk: from the lifeboat into the cathedral and along its corridor; the story takes the player into the cathedral at frame 142, the same frame as on the simulator, and the walk's hash on each map is the PC's and the calculator's: island `66e831e64361427f`, cathedral `eb31e322b54f5728`. The story: watched from where the soldiers are, it takes the simulator's steps at the simulator's frames. The props: each kind on each map, from four sides. The fight (the simulator's darklings): the oar picked up by the lifeboat and held on the screen, then swung at a darkling till it falls. The end (its golem): the golem shot till it falls, its portal, the credits, and a button on the black after them, which starts the game again on the island |
| Frame rate | In mGBA, 18.1 fps on average over the whole game as the autopilot plays it, in the HALF view (18.7 with one flat colour for the island's sky, `make ISLAND_SKY_ARGS=`); see [ISLAND.md](ISLAND.md) and [WALK.md](WALK.md) for the island and the walk across many positions. The HUD shows the frame rate, R (the render's ms) and T (a tick of the world's ms). Drawing the sprites takes 3 ms a frame on average over the check (1 ms of it finding what the walls leave open). The most is 40 ms, on the frame after a map loads, when the sheets' colours are first matched to the new palette |
| On a GBA | Not yet run on hardware |

## Build and run

Needs `arm-none-eabi-gcc` with its C++ headers (devkitARM's, or a distribution's:
`gcc-arm-none-eabi` and `libstdc++-arm-none-eabi-newlib` on Debian and Ubuntu), Python 3 with
numpy and Pillow, ffmpeg (for the sound), a host C++ compiler, and the git submodules (`git submodule update --init
--recursive`). `make check` also needs libmgba with its headers (`libmgba-dev`).

```sh
cd gba
make          # build/wanderyn.gba
make check    # its scripted twin in mGBA, headless: build/check.png, and the checks below
make shots    # each map's cameras rendered on the PC: build/shots.png, build/island_shots.png
make demo     # the whole game played by the autopilot in mGBA, recorded with its sound: build/demo.mp4
```

`make demo` (`tools/demo.sh [OUT.mp4]`) builds `build/demo.gba`, the ROM played by the autopilot
the calculator simulator's `make demo` plays by (`../native/wanderyn/autopilot.h`), on the GBA's own
clock (`src/demo_gba.h`), and `../extern/lite-godot/gba/mgba_run.c` records it as a capture card would: every screen
mGBA shows, at the GBA's 59.73 a second, and all its sound, in step. So the video is the game as the
GBA plays it, at the frame rate it shows (18.1 fps on average), music and voices and all: some
three and a quarter minutes, made in under a minute. The autopilot gives the keys of each of the
world's ticks, 20 a second, so the GBA plays the simulator's game tick for tick, whatever its frame
rate: `build/demo.txt` logs a line each second of the game (the tick, the world's hash, the story's
step, the autopilot's goal, where the player is), the same lines as the simulator's `make demo`
logs, and how much of the run the autopilot took (about 2%).

`make check` builds `build/check.gba`, the same ROM with its keys from a script and a clock that
moves 1/30 s a frame (`src/check_gba.h`): the calculator simulator's scripts and clock
(`cg50/sim/main.cpp`: the walk, the story, the props, the darklings and the golem, one after the other), on the GBA's
buttons, so the game plays out the same. `../extern/lite-godot/gba/mgba_run.c` runs it in libmgba and saves the frames
it marks: `build/check.png` (the walk), `build/story.png`, `build/props.png`, `build/fight.png` and `build/end.png`. It checks that the
walk's hash on each map, which the ROM logs, is the PC's (`../extern/lite-godot/pc/walk_hash.cpp`), that the
story took the player into the cathedral, and that the story's steps are the simulator's
(`tools/story_steps.txt`, the lines `cg50_sim ... story` prints). The ROM logs how long the
sprites took too.

**On a real GBA or Game Boy Micro**, the header needs the Nintendo logo, which the hardware
checks. The Makefile runs devkitPro's `gbafix` when it is on `PATH`; otherwise the ROM only boots
in emulators. `../release_gba.sh` puts it on a SuperFW flash cart's SD card: it builds the ROM, gives it the logo
(from a ROM on the card, without `gbafix`), copies it, deletes the patch SuperFW kept for the old one, and ejects
the card. On another cart, copy `build/wanderyn.gba` by hand.

## Sound

The music and the soldiers' lines are the game's own recordings, played from the cartridge
(`../extern/lite-godot/gba/sound_gba.h`). `../extern/lite-godot/gba/sound.py` turns each into 8-bit samples, 10,512 a second, one channel,
by ffmpeg, made loud for the GBA's small speaker: without the bass it can't play, compressed, and
turned up into a limiter to −9 dB on average. They go into the resource pack as `music_island`, `music_cathedral`,
`music_battle`, `music_fallen` and `bobLine1` to `jeffLine7`. Each map starts its music (as
`island.tscn` and `cathedral.tscn` do), and the story's `play` and `say` commands start theirs
(`native/wanderyn/game.cpp`, through `platform.h`'s `play_music` and `play_voice`; the calculator has
none and does nothing). As in the game, a piece plays once.

The music is Direct Sound A and the lines Direct Sound B, each fed by a DMA channel straight from
the recording, at timer 0's rate: nothing is mixed. The vertical blank's interrupt, the only one (it shows the frame drawn too),
counts the samples played (176 a frame) and stops a recording at its end; while a line plays, the
music is at half volume, the GBA's one step down. `make check` emulates 0.02% more frames with it.

## Controls

| Input | Walking | Flying |
|---|---|---|
| D-pad up / down | forward / back (running) | forward / back |
| D-pad left / right | turn | turn |
| L / R | strafe | strafe |
| A | jump | rise |
| B | swing or fire what you hold | sink (held) |
| Select + up / down | look up / down | look up / down |
| Select, then L / R | the view: HALF, BAR, FULL | the same |
| Select + A | stand at the map's next camera | fly to it |
| Start | fly from here | walk from here (from the map's start if you're in a wall) |

The views are the renderer's three: HALF (120 × 80, each row shown twice, or 64 and then 53 rows while frames take over 90 ms: the default, the one
that keeps the island at 15 fps or more almost everywhere), BAR (120 × 128, a 32-row bar below)
and FULL (120 × 160).

The frame is drawn into a buffer off the screen, and the vertical blank's interrupt shows it. In
the HALF view each page holds two frames, its top and bottom 80 rows (the bottom shown by BG2's
reference row), so the game draws the next frame at once, with no wait for the blank. In BAR and
FULL a frame fills a page, so it waits for its page to be shown before drawing over the other.
`make check` waits in every view, so that each frame it saves is the one on the screen.

## Sprites

The game hands its sprites to the platform before it renders the frame (`sprites_ahead`), as on
the calculator, and the GBA draws them into the frame once the renderer is done (`frame_drawn`),
before the HUD, so the HUD's text is on top (`../extern/lite-godot/gba/sprites_gba.h`).

- **Hidden by walls.** The renderer walks the map front to back and keeps, for each row, the runs
  nothing has covered yet. The GBA asks it to call back when the walk reaches the leaf a sprite
  stands in (`renderer::watch_leaf`, `leaf_reached`). Then it places the sprite
  (`sprites::place`, the calculator's projection) and copies the runs still open across the
  sprite's rows into a bit mask (`renderer::open_mask`). Those are the pixels nothing nearer
  hides, and a sprite with none is dropped there. Once the frame is drawn the sprite is drawn
  through its mask. The calculator tests each pixel against its depth buffer instead, which the GBA
  hasn't room for.
- **Drawing.** `sprites::lay` (shared with the calculator) works out where the frame's texels fall
  on the screen, with no division a pixel, and `draw_columns`, ARM code in IWRAM, draws them through
  the mask. A fire goes through the calculator's `sprites::raster`. The few divisions a sprite go to
  hop's ARM divide in IWRAM (`div16` in `angle.h`).
- **Out of view.** A thing the frame's view can't hold is passed over before it is sorted and
  turned (`sprites::in_view`), so the view is set before the sprites are gathered
  (`renderer::aim`, then `renderer::render`).
- **Colours.** Mode 4's pixels are indices into the map's 256-colour palette, which the map uses
  all of, so each sheet colour becomes the palette colour nearest it, after fading it toward the
  fog at 1/8 steps. These are kept for 16 sheets. A fire's light is added to the pixel behind it
  and the sum matched the same way, through a table of 16 levels a channel. The palette has few
  saturated colours, so fires come out paler than on the calculator and some colours shift a
  little.

- **Hidden by hills.** The island's ground is drawn after the walk, into what the walls left,
  front to back in lines of equal depth, keeping each column's top row so far. For each sprite
  it keeps a copy of those tops, across the sprite's columns and after its mask, from just
  before the first line at the sprite's depth, less a cell (`renderer::ground::watch`). Below
  that row in a column, nearer ground hides the sprite. The cell's slack is there because the
  GBA's ground cells are drawn flat, while things stand on the smooth floor the walk traces,
  which the cell they stand in can be higher than.

![The props in mGBA, each kind on each map from four sides: the island's sword, tall torch, lifeboat, oar, candle (Bob's), book and torch, then the cathedral's torch, tall torch and crossbow](docs/props.png)

## Memory

IWRAM (32 KB) is the renderer's: its hot code and data, and a stack, with none of its code and
data region to spare. Every other variable, the game's, the walk's and the libraries', is in EWRAM
(`../extern/lite-godot/gba/gba.ld`): about 225 KB of its 256 KB (31 KB free; each link prints what is used). The
renderer's arrays with an entry for each face, node and leaf are as big as the ROM's maps need
(lite-godot's `tools/map_limits.py`), so they grow with the maps and no more. 80 KB of it is for the textures, which
are copied there when a map loads if they fit (the cathedral's and the island's do), and 12 KB
for the sprites' masks and the ground's tops for them. The maps are read in place from
the cartridge.
The hardware sprites' 16 KB of video memory, which the engine has no other use for, holds more of the code that
runs each frame (`src/sprite_ram.ld`).

## Files

The game, the renderer, the ground, the HUD, the walk, the story, the map converters and the PC
renderer are shared with the fx-CG50 port and live in [../native](../native/README.md), the game, and
[lite-godot](https://github.com/alanfischer/lite-godot), the engine (`../extern/lite-godot`). What is
here is the GBA's own:

| Path | What |
|---|---|
| `../extern/lite-godot/gba/platform_gba.cpp` | the GBA's side of `platform.h` (mode 4's pages and palette, the views, the buttons, the clock, the texture RAM, the resource pack), and `main()` |
| `../extern/lite-godot/gba/sprites_gba.*` | the sprites: their masks from the renderer's walk, their colours matched to the map's, drawn into the frame |
| `src/check_gba.h` | the check's scripts, clock and walk hashes (`make check`) |
| `src/demo_gba.h`, `tools/demo.sh` | the demo: the autopilot's game, every frame saved, as a video (`make demo`) |
| `src/gamedata.S` | the maps, their hulls and the resource pack with the sprites, in the cartridge |
| `../extern/lite-godot/gba/crt0.s`, `gba.ld`, `gba.h` | start-up, memory map, registers, timers, mGBA's log and the stack check |
| `../extern/lite-godot/gba/span_arm.s` | the perspective span in ARM (the C in `render.cpp` draws the same, on the PC) |
| `../extern/lite-godot/gba/ground_arm.s` | the island's ground columns in ARM: see [ISLAND.md](ISLAND.md) |
| `../extern/lite-godot/gba/fixed16_gba.*`, `fixed16_sqrt.h` | hop's fixed-point divide (and square root and multiply) in ARM, in IWRAM, the same bits as hop's own |
| `../extern/lite-godot/gba/mgba_run.c` | runs a ROM in libmgba: prints its log, saves the frames it marks |
| `tools/story_steps.txt` | the story's steps in the simulator's run, for the check |
| `../extern/lite-godot/gba/gbaheader.py` | header title and checksum, for emulators |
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
2. **The rest of the game** goes into `native/wanderyn/game.cpp`, for both builds at once.
3. **The darklings' line of sight is slow.** Since the darklings and the golem came in, a frame
   takes about 60% more CPU than before (`make check` emulates 39,220 frames, against 24,135
   without them). The cast's step is about 59 ms a frame, and most of it is
   `creature.gd`'s `sees()`: `troupe::clear_line()` samples
   `renderer::point_leaf` every 8 units, about 150 µs each, for every idle or chasing darkling,
   every frame. The bodies add about 11%. The fix (one trace through the hulls, or a check every
   few frames) changes when a darkling notices the player, so it must change in
   `darkling.gd` for Godot too, and the creature tests, the simulator and `make check` follow.
