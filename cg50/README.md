# Wanderyn on the Casio fx-CG50: the island and the cathedral

The game is shared with the GBA build: it is [../native](../native/README.md)'s `game.cpp`, on
the calculator's side of `platform.h` (`src/cg50.cpp` and `src/platform_gint.cpp`). What follows
calls it the demo, as it was when it lived here.

A first step from the GBA port ([../gba](../gba/README.md)) to the fx-CG50 (Graph 90+E): the
software renderer the GBA uses ([../native](../native/README.md)) on the calculator's colour
screen, and the GBA walk's player in it: pmove's movement with hop::lite collision against the
map's BSP hulls and the island's ground, so you run, jump, climb stairs and slide along walls. F4
switches to flying through walls. The renderer's 120-column frame is scaled up to fill most of the
396 × 224 display.

The demo starts as the game does, on the island at the lifeboat (the game's player start, the
south tip). The way into the cathedral is the game's own: at the island's north end, a narrow
hole at the foot of the stone tower's north wall, by a small torch. Drop into it (or fly close
to it) and the cathedral loads, within 2 m of the map's `LoadLevel2` story point: the game's own
story decides it (`scripts/story/story.gd`, which the Godot game runs too, as C++ here), reading the point
from the map.

Bob, Jeff and Fred are on the island too, where the map puts them, and play their part of the
story: walk up to Bob, who talks to you, walks to the next points and runs off; Jeff and Fred take
turns talking, then run ahead through their points to the cellar. They are sprites rendered from
the game's own soldier model (`native/tools/render_sprites.gd`), from 8 directions, standing,
running and talking, and drawn at the screen's own resolution over the scaled-up frame: walls and
hills hide them, at the frame's resolution. There is no sound, so a line shows as a caption
("BOB: LINE 2") for as long as the game's recording of it lasts. They walk straight to each point
over the ground, with nothing to stop them.

The props the maps place are sprites too, rendered from their game scenes the same way and
standing where the maps put them: the torches and tall torches (a wall torch with its fire), the
candle, the book, the sword, the oar, the crossbow and the lifeboat, on both maps. The sword, the
oar and the lifeboat, which fall into place in the game, drop to the floor under them. The
portal is there too, hidden until the story shows it. In the cathedral the renderer now keeps
depth as on the island, so walls hide the props there too. The fires burn: each wall torch's,
the tall torches' and the campfires, as the game's flame sprites looping, their light added to
what is behind them.

The sprites are not in the add-in but in a resource pack beside it: **copy `Wanderyn.res` to
the root of the calculator's storage memory, with the add-in**. It holds a sheet for each soldier
(about 95 KB each, 15 colours to a soldier), each prop (91 KB for all nine, the portal 53 KB
of it) and each fire (13 KB for the three): 386 KB. It is where more models' sprites go later (`native/src/resources.h`, written by
`native/tools/resources.py`); each entry is read into RAM when the add-in starts. gint leaves
about 440 KB of RAM free after the add-in's own and the screen's, so they should fit with some
55 KB to spare; under the island's name at the start, the add-in shows how much the sprites
took and how much RAM is left. Without the pack the soldiers still play their part, unseen, and
the island's banner says so; if the sprites don't all fit, it says that. `make sim` runs the same
island and cathedral walk as before; `build/cg50_sim ... OUTDIR story` (the simulator's own story
script) flies along to watch the soldiers' scenes through to the cellar, and `... OUTDIR props`
flies round the props.

![The story on the PC simulator: Bob talking, then at the first point; Jeff and Fred taking turns, then Jeff by the first points](docs/soldiers.png)

![Props on the PC simulator: the lifeboat, the candle by Bob, the book, a torch on the island, the cathedral's tall torch and crossbow](docs/props.png)

On the island the buildings and the terrain are depth tested against each other, which the GBA
build doesn't do: a hill hides the fort behind it, and the ground hides wall foundations below
it. The terrain is also smoothed: heights blend from cell to cell and colours are dithered
between cells, where the GBA draws each 0.8 m cell as a flat block. See "Depth between buildings
and terrain" and "Smoothing the terrain" below.

![The demo on the PC simulator: the island from the lifeboat, running and flying over it, dropping into the hole by the tower, and walking in the cathedral](docs/sim.png)

## Status

| | |
|---|---|
| Code | `native/src/game.cpp` (the game, shared with the GBA: the two levels, walk and flight, the story, HUD), `native/src/walk.cpp` (the player: pmove, hop::lite, the hulls), `src/cg50.cpp` (the screen: scaling, sprites, views, key help), `src/platform_gint.cpp` (gint), `CMakeLists.txt` (fxSDK) |
| PC simulator (`make sim`) | Runs: the frames above, from the lifeboat to the hole by the tower (the cathedral loads at frame 142) and on in the cathedral. Its walk check prints the GBA walk's `WALK_HASH` for each map, island `130b63f37eafcd12` and cathedral `eb31e322b54f5728`, the same as `gba/`'s `walk_host` |
| Big-endian check (`make sim-be`) | Passes: the demo on a big-endian CPU (PowerPC under qemu), with the blobs the calculator gets, draws the PC's frames pixel for pixel and walks both maps bit for bit |
| SH4 build (`fxsdk build-cg`) | Builds with no warnings (GCC 14.1, gint 2.11, the stable fxSDK) with `./build_casio.sh`: a 1,808,136-byte add-in (of the 2 MB an add-in may be), using 235,872 bytes of static RAM; 1,895,084 bytes with `--hop`. Not yet run on a calculator since the game moved to `native/` |
| On a calculator | The cathedral runs, flying and walking: 25 fps walking in BIG view. The island start is built and checked, not yet run on one |

The renderer and the hull trace are integer only and read their blobs in place, so what they
need of a new CPU is the blobs in that CPU's byte order. The SH4 runs add-ins **big-endian**; the
GBA and the PC are little-endian. `native/tools/convert.py --big-endian` and
`native/tools/convert_hulls.py --big-endian` write them for it, and `make sim-be` is the check that
nothing depends on byte order: the frames and the walk match bit for bit.

## Why the fxSDK and gint

Two toolchains build fx-CG50 add-ins: Lephenixnoir's **fxSDK with the gint kernel**, and the
older **PrizmSDK with libfxcg**. This uses gint:

- **The whole screen, fast.** gint drives the display itself: 396 × 224, with `dupdate()` sending
  the VRAM by DMA. libfxcg draws through the OS: 384 × 216, and a slower copy to the screen.
- **More RAM.** gint's link script gives an add-in 491 KB of static RAM, and malloc beyond
  that. libfxcg's link script assumes 64 KB. The demo alone needs about 190 KB.
- **Keys and timers for a game.** `keydown()` for held keys, a TMU-backed microsecond clock
  (`timer_configure()`), and overclock levels (F4 is 232 MHz) when the full port needs them.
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
again. On macOS, install `Lephenixnoir/fxsdk:noudisks2`: UDisks2 is Linux's. `build_casio.sh`
below does all of this for you.

Then, with python3, numpy and Pillow (`pip install numpy pillow`), and the git submodules (hop,
hop-godot and pmove-godot, under `extern/`):

```sh
git submodule update --init --recursive
./build_casio.sh   # from the repository's top: -> cg50/Wanderyn.g3a and cg50/Wanderyn.res
```

`build_casio.sh` checks for what the build needs. If something is missing it says what, and
offers to install it: on macOS through Homebrew (with Xcode's Command Line Tools), on Debian or
Ubuntu through apt, then GiteaPC and the fxSDK, gint and the cross-compiler through it, the steps
above (30 to 60 minutes, once; `--install` skips the question, `--no-install` never installs).
Then it runs `fxsdk build-cg` in `cg50/` (also `make g3a` there) and lists the two files with
their sizes. `--clean` rebuilds from scratch.

The build converts both maps and their hulls with `--big-endian` (it runs `make maps-be` here,
so the maps' sources and the island's sky and fog are the GBA build's, from `native/maps.mk`),
generates the renderer's tables, and links the four blobs into the add-in, where they are read in
place. The island's ground is converted with `--ground-trim` (below), which needs a host C++
compiler for `grow_ground` (`HOSTCXX`, default `g++`).

### Fitting the island

An add-in may be at most 2 MB. The GBA's island blob is 1.9 MB, because its ground grid is
512 × 512 cells with a 128-cell margin of open sea on every side, there so the GBA's ARM ground
loop never reads off the grid. The calculator's ground loop is the C one, which draws sea off the
grid instead, so `convert.py --ground-trim` keeps only the island's 256 × 256 cells (checking
that everything it drops is sea) and moves the corner to match: a 1.3 MB blob. The ground's
hull grids are separate data and are kept byte for byte, so the walk is the same, hash for hash.

PC side, no calculator toolchain needed:

```sh
make sim       # the demo on the PC, a scripted walk and flight from the island into the
               # cathedral: build/sim/*.ppm, build/sim.png, and each map's WALK_HASH
make sim-be    # the same big-endian under qemu-ppc, checked against make sim
```

### Full hop or hop::lite

The walk runs on `hop::lite` by default. One switch moves it to the full `hop` simulator, with the
same level, player and code (`native/src/walk_player.h` picks the world):

```sh
./build_casio.sh --hop                              # from the top: cg50/WandHop.g3a, "Wanderyn hop"
fxsdk build-cg -c -DPHYSICS=hop && fxsdk build-cg   # the same by hand, in cg50/
fxsdk build-cg -c -DPHYSICS=lite && fxsdk build-cg  # back to Wanderyn.g3a (build_casio.sh without --hop)
make sim PHYSICS=hop                                # the PC sim on full hop (make clean first)
```

`release_casio.sh --hop` copies `WandHop.g3a` to the calculator in its place.

The full-hop add-in has its own name, so both can sit on the calculator side by side. Full hop
traces the same level shapes as lite (a lite traceable is hop's `simple_traceable`, which a hop
shape takes through `hop::make_traceable`), so the two walk the same: the sim's frames and both
maps' `WALK_HASH` match. The GBA stays on lite: the cart has no IWRAM left for full hop.

## Install on the calculator

1. Connect the fx-CG50 to the computer with its USB cable.
2. On the calculator, pick **USB Flash** (or press F1) on the "Select Connection Mode" screen.
3. It appears as a USB drive, NO NAME. From the repository's top, run `./release_casio.sh`:
   it builds, copies `Wanderyn.g3a` and `Wanderyn.res` to the drive's top folder (on macOS,
   `/Volumes/NO NAME`; set `CASIO_VOLUME` for another place) and ejects it. `--no-build`
   copies what was built last; `--no-eject` leaves it mounted. By hand: copy the two files to
   the drive's top folder and eject it.
4. Unplug the cable.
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
| F4 | fly from here | walk from here (from the level's start if you're in a wall or outside the map) |
| F1 / F2 / F3 | view: BIG, GBA, FAST | the same |
| EXE | in the cathedral: stand at the next camera on a tour of it | fly to it |
| MENU | the calculator's main menu (Wanderyn carries on when you come back) | |
| EXIT | quit | |

The walk is the GBA walk's player (`native/src/walk_player.h`), Wanderyn's numbers: run 10 m/s,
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

From the SH4 build: 1,808,136 bytes in the add-in, of the 2 MB an add-in may be: about 102 KB of
code, the island's 1,311,996-byte blob and its 122,980 bytes of hulls, and the cathedral's
176,132-byte blob and its 46,716 bytes of hulls, all read in place (the sprites are in
`Wanderyn.res`, beside it). That leaves about 289 KB for more code and data before blobs have to
move out to files. Static RAM is 235,872 bytes (the renderer's buffers, the 38 KB frame, the 38 KB depth buffer, the walk's few KB) of
gint's 491 KB; the second map adds none, because only one is loaded at a time.

## Depth between buildings and terrain

The renderer draws the BSP first, each pixel once, and the terrain fills what it left. On the
GBA the BSP always wins, so a building behind a hill shows through it (`gba/ISLAND.md`, Limits).
This build compiles the renderer with `RENDER_DEPTH` (`native/src/render.h`): on a map with terrain,
each BSP pixel also stores its depth (as 262,140 / z, 16 bits) in a 38 KB buffer, and the
terrain draws over a BSP pixel where it is nearer. The cathedral has no terrain, so it skips the
buffer. Over the GBA benchmark's 64 island cameras this changes 10,350 pixels in 34 of them.

The cost is an add and a store for each BSP pixel on the island (about a tenth of the screen
there), and a depth check where the terrain meets a BSP pixel. The HUD's R shows what it comes to
on the calculator. The terrain's depth is its sample line's, and the lines are z / 16 apart, so
where a wall meets the ground the edge can be a pixel or two off.

Only the C loops have it. The GBA runs the ARM span and ground loops, without `RENDER_DEPTH`, and
draws exactly as before.

## Smoothing the terrain

The terrain's grid has a cell every 0.8 m (32 map units), each one height and one colour. Drawn
as it is, as on the GBA, each cell is a flat block with a step at its edge, which reads as big
voxels up close. This build compiles the ground with `GROUND_SMOOTH` (`native/src/ground.cpp`):
each sample's height is blended from the four cells round it, from cell centre to cell centre,
so slopes are smooth, and its colour is one of those four cells' colours, picked by an 8×8
ordered dither. The colours are palette indices, so they can't be mixed, only dithered. The
dither is laid on the ground (eight to a cell each way), not on the screen, so it stays put as
the view moves rather than shimmering.

It needs no memory beyond a 64-byte table. Each sample reads four cells instead of one and does
a few multiplies; the ground takes about 6,000 samples a frame, which should come to a small part
of the frame (an estimate: the HUD's R shows it on the calculator). The walk still uses the
hulls, so where the drawn ground is between two cells' heights the feet can be a few centimetres
off it. Only the C loops have it, and the GBA build draws exactly as before.

## Shared with the GBA build

The calculator keeps no copies of the GBA code, and neither build reaches into the other: what
both need is in [../native](../native/README.md), and a change there reaches both builds. That is
the game itself (`game.cpp`: the two maps and the way between them, walking and flying, the
story told, the HUD), the walk (`walk.cpp`), the renderer, ground and HUD, the story (`story.h`,
`story_gen.h`, made from the Godot game's `story.gd`), the soldiers who play it and their sprites
(`cast.h`, `sprites.h`), the free camera (`flight.h`), the player's world and its numbers
(`walk_player.h`, `walk_script.h`), the map converters and their settings (`native/maps.mk`), and
the PC tools. The renderer and ground differ here only by two calculator-only switches,
`RENDER_DEPTH` and `GROUND_SMOOTH`.

The game asks its machine for everything through `native/src/platform.h`. What stays here is the
calculator's answer: its screen (`src/cg50.cpp`: scaling 120 columns to 396 × 224, RGB565, the
sprites drawn over it, the views and the key help), its keys, clock and resource pack
(`src/platform_gint.cpp` on the calculator, `sim/main.cpp` on the PC), and the CMake build.

## Files

| Path | What |
|---|---|
| `src/cg50.cpp`, `cg50.h` | the calculator's side of `native/src/platform.h` that the add-in and the simulator share: the frame scaled onto the screen with the sprites over it, the views, the keys as the game's actions, the key help |
| `src/platform_gint.cpp` | the rest of it on gint: the VRAM and its update, the keys, the clock, `Wanderyn.res`; `main()` |
| `src/mapdata.S.in` | the blobs in the add-in (CMake fills in their paths) |
| `sim/main.cpp` | the rest of it on the PC: a scripted walk and flight from the island into the cathedral, frames to PPM, each map's walk hash |
| `CMakeLists.txt` | the fxSDK build |
| `Makefile` | the simulator, the big-endian check, the big-endian maps (`make maps-be`, which CMake runs), `make g3a` |
| `assets-cg/` | the menu icons, 92 × 64, from a render of the nave |
| `PLAN.md` | from this demo to the full port, and Wizard Wars |
