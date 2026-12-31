# Wanderyn on the Casio fx-CG50: the island and the cathedral

The game is shared with the GBA build: it is [../native](../native/README.md)'s `game.cpp`, on
the calculator's side of `platform.h` (`src/cg50.cpp` and `src/platform_gint.cpp`). What follows
calls it the demo, as it was when it lived here.

A first step from the GBA port ([../gba](../gba/README.md)) to the fx-CG50 (Graph 90+E): the
software renderer the GBA uses ([lite-godot](https://github.com/alanfischer/lite-godot)'s) on the calculator's colour
screen, and the GBA walk's player in it: pmove's movement with hop::lite collision against the
map's BSP hulls and the island's ground, so you run, jump, climb stairs and slide along walls. F4
switches to flying through walls. The renderer's frame, 240 columns in the SHARP view it starts in
(120 in the others), is scaled up to fill most of the 396 × 224 display, with the CPU at 232 MHz.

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
hills hide them, at the frame's resolution. There is no sound, so a line shows as a caption of
its words, written down from the game's recording, for as long as the recording lasts. They walk
straight to each point over the ground, with nothing to stop them.

The darklings are there too, where the maps put them, and do as they do in the game, because
they are the game's own script (`scripts/darkling.gd`, on `scripts/creature.gd`, which Godot runs too, as C++
here, as the story is): the island's wait unseen till you or the soldier they're after come near,
fall from the sky and roll at you, get up, chase, strike and leap; the cathedral's stand and
hunt. They and the soldiers are bodies in the player's own physics world, each moved by the
player's move (pmove) at the velocity its script asks for, as the game's creatures are: they fall,
step up and slide along walls as the player does, and they and the player can't walk through each
other. Walk over the oar (by the lifeboat) or the sword to pick it up and press **5** to swing it:
two blows from the oar, one from the sword, take a darkling down. The cathedral's crossbow fires
a bolt where you look instead, straight at 25 m/s until it meets a wall or a body, which it hurts
(4: twice a darkling's health), with everyone whose feet are within 0.8 m of where it stops. As in
the game, they can't hurt you, and you can't hurt a soldier; he falls to one blow of a darkling's, and is gone.
How a blow lands, on anyone, is `creature.gd`'s; picking up, the swing and a bolt's flight are the game's own
rules too, shared the same way (`scripts/weapon.gd`, `bolt.gd`).

The cathedral ends as the game does, with its golem. It stands till you come within 10 m, roars
(it can't be hurt till the roar is over), then walks at you and, from 10 m, throws a rock every
two seconds; as in the game, the rocks can't hurt you (they are drawn three times
the game's size, or they'd be a grey pixel or two before the grey walls). Ten bolts (or many more blows) bring it
down. It is the game's own script as the darklings are (`scripts/golem.gd`, C++ here).
It leaves the portal, and walking into it plays the credits: the game's six screens, each fading
in, 5 for the next, and after the last a fade to black, where any key starts the game again and EXIT leaves.

The props the maps place are sprites too, rendered from their game scenes the same way and
standing where the maps put them: the torches and tall torches (a wall torch with its fire), the
candle, the book, the sword, the oar, the crossbow and the lifeboat, on both maps. The sword, the
oar and the lifeboat fall into place by physics, as in the game (`native/wanderyn/falling.h`), and a
weapon swapped for another is thrown ahead of you; the crossbow hangs where the map has it until
it is first taken, as the game's does. The
portal is there too, hidden until the story shows it. In the cathedral the renderer now keeps
depth as on the island, so walls hide the props there too. The fires burn: each wall torch's,
the tall torches' and the campfires, as the game's flame sprites looping, their light added to
what is behind them.

The sprites are not in the add-in but in a resource pack beside it: **copy `Wanderyn.res` to
the root of the calculator's storage memory, with the add-in**. It holds a sheet for each soldier
(about 47 KB each, 15 colours to a soldier), the darkling (102 KB), the golem (182 KB), each prop
(89 KB for all nine, the portal 53 KB of it) and each fire (10 KB for the three), the portal's swirl (9 KB), and the six
credits screens (25 KB each, 224 × 224 in 16 colours, `extern/lite-godot/tools/image.py`): 672 KB. Every
sheet is drawn at 80 pixels to 2.2 m (the golem, at 44, is coarser), and the soldiers run in 4
frames and talk in 2, so that the darklings fit too. It is where more models' sprites go later
(`extern/lite-godot/src/resources.h`, written by `extern/lite-godot/tools/resources.py`). Each map reads the sheets it
uses into RAM as it loads, in place of the last map's: the island 334 KB (no golem), the
cathedral 394 KB (no soldiers); a credits screen is read while it shows. gint leaves about 440 KB
of RAM free after the add-in's own and the screen's, so they should fit with some 45 KB to spare
in the cathedral. Without the pack the soldiers still play their part, unseen, and the
banner says so; if the sprites don't all fit, it says that. `make sim` runs the same
island and cathedral walk as before; `build/cg50_sim ... OUTDIR story` (the simulator's own story
script) flies along to watch the soldiers' scenes through to the cellar, `... OUTDIR props`
flies round the props, `... OUTDIR darklings` picks up the oar and fights the darkling that
waits for the player near Bob, `... OUTDIR crossbow` picks up the crossbow in the cathedral
and fires two bolts, and `... OUTDIR golem` picks it up, fights the golem, walks into its portal,
pages through the credits, and starts the game again. `make demo` (`sim/demo.sh [OUT.mp4]`) plays the whole game by
its keys, an autopilot steering for whatever the story wants next (`../native/wanderyn/autopilot.h`,
the GBA's `make demo` too), and records it as a video (`build/demo.mp4`; it needs ffmpeg).

![The story on the PC simulator: Bob talking, then at the first point; Jeff and Fred taking turns, then Jeff by the first points](docs/soldiers.png)

![A darkling on the PC simulator: falling from the sky, rolling, getting up, then coming for the player](docs/darklings.png)

![Props on the PC simulator: the lifeboat, the candle by Bob, the book, a torch on the island, the cathedral's tall torch and crossbow](docs/props.png)

On the island the buildings and the terrain are depth tested against each other, which the GBA
build doesn't do: a hill hides the fort behind it, and the ground hides wall foundations below
it. The terrain is also smoothed: heights blend from cell to cell and colours are dithered
between cells, where the GBA draws each 0.8 m cell as a flat block. And walls and floors are lit
by the maps' own lightmaps, so light falls off across them as in the game, where the GBA gives
each face one level. See "Depth between buildings and terrain", "Smoothing the terrain" and
"Lighting" below.

![The demo on the PC simulator: the island from the lifeboat, running and flying over it, dropping into the hole by the tower, and walking in the cathedral](docs/sim.png)

## Status

| | |
|---|---|
| Code | `native/wanderyn/game.cpp` (the game, shared with the GBA: the two levels, the story, the credits), `extern/lite-godot/src/loop.cpp` (the frame loop: walk and flight, views, HUD), `extern/lite-godot/src/walk.cpp` (the player: pmove, hop::lite, the hulls), `src/cg50.cpp` (the screen: scaling, sprites, views, key help), `src/platform_gint.cpp` (gint), `CMakeLists.txt` (fxSDK) |
| PC simulator (`make sim`) | Runs: the frames above, from the lifeboat to the hole by the tower (the cathedral loads at frame 142) and on in the cathedral. Its walk check prints the GBA walk's `WALK_HASH` for each map, island `0d5d5d908ccfb283` and cathedral `8889314c893b48e6`, the same as `gba/`'s `walk_host` |
| Big-endian check (`make sim-be`) | Passes: the demo on a big-endian CPU (PowerPC under qemu), with the blobs the calculator gets, draws the PC's frames pixel for pixel and walks both maps bit for bit |
| SH4 build (`fxsdk build-cg`) | Builds with no warnings (GCC 14.1, gint 2.11, the stable fxSDK) with `./build_casio.sh`: a 2,078,548-byte add-in (of the 2 MB an add-in may be), using 277,728 bytes of static RAM. With `--hop` it is some 19 KB too big to link. Not yet run on a calculator since the game moved to `native/` |
| On a calculator | The cathedral runs, flying and walking: 25 fps walking in BIG view, before the 232 MHz clock, SHARP and lighting. Those, the island start, the darklings, the golem and the credits are built and checked, not yet run on one |

The renderer and the hull trace are integer only and read their blobs in place, so what they
need of a new CPU is the blobs in that CPU's byte order. The SH4 runs add-ins **big-endian**; the
GBA and the PC are little-endian. `extern/lite-godot/tools/convert.py --big-endian` and
`extern/lite-godot/tools/convert_hulls.py --big-endian` write them for it, and `make sim-be` is the check that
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
so the maps' sources and the island's sky and fog are the GBA build's, from `native/wanderyn/maps.mk`),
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
same level, player and code (`extern/lite-godot/src/walk_player.h` picks the world):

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
| 5 | swing the oar or sword, or fire the crossbow, once picked up; in the credits, the next screen | |
| F4 | fly from here | walk from here (from the level's start if you're in a wall or outside the map) |
| F1 / F2 / F3 / F5 | view: BIG, GBA, FAST, SHARP | the same |
| F6 | the CPU's clock: 232 MHz (the start) or as the calculator had it | the same |
| OPTN | lighting: the lightmaps (the start) or each face's one level | the same |
| MENU | the calculator's main menu (Wanderyn carries on when you come back) | |
| EXIT | quit | |

The walk is the GBA walk's player (`extern/lite-godot/src/walk_player.h`), Wanderyn's numbers: run 10 m/s,
walk 5, jump 6, gravity 1.5 g, 40 map units to the metre. The world ticks 20 times a second, as
on the GBA: the player, the soldiers, the darklings, the golem, the bolts and the story, each tick
with the keys of the frame it falls in. The frame is drawn between the last two ticks, everyone
where they were between them, so the frame rate isn't tied to the tick rate, and the same keys
tick by tick play the same game at any frame rate. `... OUTDIR ticks [golem]` checks it: standing
before a darkling (or the golem) for 1200 ticks, it prints the world's hash after each frame's last
tick, the same with any `SIM_FRAME_US` (the frame's length, 33333) and with `SIM_JITTER`.

The top line shows frames a second, then R: the renderer's milliseconds a frame, and, walking,
T: the milliseconds a tick of the world takes. Under it: the view, the mode, the CPU's clock and LIT
while the lightmaps are on. Those are the real numbers for this CPU: F6 and OPTN switch the clock
and the lighting, so each one's cost shows.

The demo runs the CPU at 232 MHz (gint's and Ptune's F4: the CPU twice its usual 116 MHz, the
bus as usual), and leaves it as it was on EXIT. That speed is the community's usual overclock,
but it is still more than Casio runs it at, and it uses the battery faster.

## The views

The renderer draws 120 columns, or 240 here (`RENDER_WIDE`, which also makes a pixel one byte,
not the GBA's 16-bit pair). The horizontal field of view is 90 degrees either way, so the
horizontal focal length is half the columns. Each view keeps the picture square: its vertical
focal length is (columns / 2) × (screen pixels per column) / (screen pixels per row), and 240
over that must be a whole even number (the renderer's `ky`), which leaves 120 or 60.

| View | Rendered | On screen | Pixels drawn |
|---|---|---|---|
| SHARP (F5, the default) | 240 × 148, focal 120 | 360 × 222: columns and rows each 1.5 pixels (1 and 2 by turns) | 35,520 |
| BIG (F1) | 120 × 148, focal 120 | 360 × 222: 3 wide, rows 1.5 tall | 17,760 |
| GBA (F2) | 120 × 160, focal 120 | 240 × 160: the GBA's full view, pixel for pixel | 19,200 |
| FAST (F3) | 120 × 74, focal 60 | 360 × 222 in 3 × 3 blocks | 8,880 |

SHARP is twice BIG's pixels for the spans and the ground; the BSP walk, the faces' setup and the
edges cost the same. On the PC its frames take 1.3 times BIG's in the cathedral and 1.6 times on
the island; the 232 MHz clock is there to pay for it.

## Memory

From the SH4 build: 2,078,548 bytes in the add-in, of the 2 MB (2,097,152 bytes) an add-in may be: about 150 KB of
code, the island's 1,409,304-byte blob (with its lightmaps and their entries) and its 122,980 bytes
of hulls, and the cathedral's 266,312-byte blob and its 46,716 bytes of hulls, all read in place
(the sprites and the credits' pictures are in `Wanderyn.res`, beside it). That leaves about 18 KB,
so the full port's data will have to move out to files. Static RAM is 277,728 bytes (the
renderer's buffers, the 35 KB frame, a byte a pixel, the 71 KB depth buffer, the walk's few KB,
room for 24 bodies) of gint's 491 KB; the sprites take what is left, and each map's banner shows
what that leaves. The second map adds none, because only one is loaded at a time.

## Depth between buildings and terrain

The renderer draws the BSP first, each pixel once, and the terrain fills what it left. The
GBA keeps only a coarse depth, a byte for each 4 x 4 pixels (`gba/ISLAND.md`, Limits).
This build compiles the renderer with `RENDER_DEPTH` (`extern/lite-godot/src/render.h`): on a map with terrain,
each BSP pixel also stores its depth (as 262,140 / z, 16 bits) in a 38 KB buffer, and the
terrain draws over a BSP pixel where it is nearer. The cathedral has no terrain, so it skips the
buffer. Over the GBA benchmark's 64 island cameras this changes 10,350 pixels in 34 of them.

The cost is an add and a store for each BSP pixel on the island (about a tenth of the screen
there), and a depth check where the terrain meets a BSP pixel. The HUD's R shows what it comes to
on the calculator. The terrain's depth is its sample line's, and the lines are z / 16 apart, so
where a wall meets the ground the edge can be a pixel or two off.

Only the C loops have it. The GBA runs the ARM span and ground loops, without `RENDER_DEPTH`, on
its own coarser depth.

## Smoothing the terrain

The terrain's grid has a cell every 0.8 m (32 map units), each one height and one colour. Drawn
as it is, as on the GBA, each cell is a flat block with a step at its edge, which reads as big
voxels up close. This build compiles the ground with `GROUND_SMOOTH` (`extern/lite-godot/src/ground.cpp`):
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

## Lighting

GoldSrc maps carry a lightmap for each face: a luxel every 16 texels, from the map compiler's
light. The GBA build gives each face the average of its lightmap, one colormap row, so a wall is
one flat level, with a step at each face's edge. This build converts its maps with
`--lightmaps` and compiles the renderer with `RENDER_LIGHT`: each face keeps its lightmap (a byte
a luxel, its light level), and each span reads it at each 16-pixel segment's ends, bilinear
between the four luxels round the texel there, and steps the light across the segment with the
texture, each pixel taking its own colormap row. The palette's 32 light levels are its only
shades, so light changes in small steps across a wall rather than smoothly.

Faces merged by the converter take their parts' lightmaps on one grid. Faces with no lightmap
(full bright stained glass, the sky) keep their one level. The cathedral keeps every luxel (73
KB); the island keeps one for each 2 × 2 (`--lightmaps 2`, 34 KB), to fit the add-in's 2 MB.

![Two cathedral cameras at 240 columns: each face one level (left), and lit by its lightmap (right)](docs/lighting.png)

On the PC a lit frame takes 1.4 times an unlit one in the cathedral (its walls are most of each
frame) and the same on the island (mostly ground). OPTN turns it off, to compare on the
calculator.

## Shared with the GBA build

The calculator keeps no copies of the GBA code, and neither build reaches into the other: what
both need is in [../native](../native/README.md) and lite-godot, and a change there reaches both builds. That is
the game itself (`game.cpp` on the engine's `loop.cpp`: the two maps and the way between them, walking and flying, the
story told, the HUD), the walk (`walk.cpp`), the renderer, ground and HUD, the story (`story.h`,
`story_gen.h`, made from the Godot game's `story.gd`), the soldiers who play it and their sprites
(`cast.h`, `sprites.h`), the free camera (`flight.h`), the player's world and its numbers
(`walk_player.h`, `walk_script.h`), the map converters and their settings (`native/wanderyn/maps.mk`), and
the PC tools. The renderer and ground differ here only by four calculator-only switches,
`RENDER_DEPTH`, `RENDER_WIDE`, `RENDER_LIGHT` and `GROUND_SMOOTH`.

The game asks its machine for everything through `extern/lite-godot/src/platform.h`. What stays here is the
calculator's answer: its screen (`src/cg50.cpp`: scaling 120 or 240 columns to 396 × 224, RGB565,
the sprites and spots drawn over it, the credits' pictures, the views and the key help), its keys,
clock (and its 232 MHz switch) and resource pack (`src/platform_gint.cpp` on the calculator,
`sim/main.cpp` on the PC), and the CMake build.

## Files

| Path | What |
|---|---|
| `src/cg50.cpp`, `cg50.h` | the calculator's side of `extern/lite-godot/src/platform.h` that the add-in and the simulator share: the frame scaled onto the screen with the sprites over it, the views, the keys as the game's actions, the key help |
| `src/platform_gint.cpp` | the rest of it on gint: the VRAM and its update, the keys, the clock, `Wanderyn.res`; `main()` |
| `src/mapdata.S.in` | the blobs in the add-in (CMake fills in their paths) |
| `sim/main.cpp` | the rest of it on the PC: a scripted walk and flight from the island into the cathedral, frames to PPM, each map's walk hash |
| `CMakeLists.txt` | the fxSDK build |
| `Makefile` | the simulator, the big-endian check, the big-endian maps (`make maps-be`, which CMake runs), `make g3a` |
| `assets-cg/` | the menu icons, 92 × 64, from a render of the nave |
| `PLAN.md` | from this demo to the full port, and Wizard Wars |
