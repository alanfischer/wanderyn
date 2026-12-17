# Wanderyn on the Game Boy Advance: the cathedral renderer spike

This is spike **0a** from the GBA port plan (`wizardwars/plans/gba_port.md`), run on Wanderyn's
cathedral instead of a Wizard Wars map: one GoldSrc map, converted offline and drawn by a
software renderer on the GBA's ARM7 (16.78 MHz, no FPU, no divide). It answers one question:
**can a GBA draw this map, textured, first person, fast enough to build a game on?**

The plan's exit criterion: textured at 15 fps or more in 90% of sampled positions.

![mGBA frames: the full view, the view with a status bar, the half-rows view, and the results screen](docs/mgba.png)

## Results

64 sample positions: the player start and 63 random spots at eye height on floors, each with a
random heading. The ROM times every one with the GBA's own timers. These are mGBA's cycle counts,
with cart wait states set as carts run them (3/1, prefetch on).

| View | Pixels drawn | Median | 90% of positions at least | Worst | Positions at 15+ fps |
|---|---|---|---|---|---|
| Full screen | 120 × 160 (double-wide pixels) | 19.7 fps | 12.2 fps | 8.4 fps | 46 / 64 |
| Status bar of 32 rows | 120 × 128 | 23.5 fps | 13.8 fps | 9.2 fps | 52 / 64 |
| Half the rows, each shown twice | 120 × 80 | 34.3 fps | 18.1 fps | 12.9 fps | 63 / 64 |

(Cheaper per-face work, for Wizard Wars' bigger maps, took 13% off the mean frame here: see
[WALK.md](WALK.md). Before, these were 17.4, 20.8 and 30.9 fps at the median.)

**The half-rows view passes**: 63 of 64 positions are at 15 fps or more, and passing needs 58.
The full screen and the status bar do not pass: most views run at 15 fps or more, but the open
nave with its pillars drops to 8–12 fps.

### Where the time goes

Over all 64 positions (`make buckets`):

| Part | Full view | Half rows |
|---|---|---|
| Filling spans (texels, colormap, stores, and the divide every 16 pixels) | 61% | 50% |
| Finding each row's undrawn runs (the coverage lists) | 18% | 15% |
| Transforming, clipping and projecting faces | 8% | 14% |
| The BSP walk, frustum and occlusion tests | 5% | 8% |
| Edge walking | 3% | 4% |
| Texture gradient setup | 3% | 5% |

In the half-rows view the positions that miss 15 fps are geometry-bound: `make profile` (PC
samples of those renders in mGBA) puts only about 13% of their time in the pixel loops, and the
rest spread over the face pipeline, the coverage lists and the walk, none of it above 12%.

The pixel loop itself is near the floor: 7 instructions, about 15 cycles a pixel, roughly 310K cycles for a
full screen, which is a quarter of a 15 fps frame. The rest is per-span and per-face overhead.
Busy views have 1,500–2,400 spans of 8–10 pixels (pillars cut every row), and each span pays
for its own perspective divides.

### What got it here

Full view, from the first build to now:

| Step | Median | 90% at |
|---|---|---|
| First working build | 11.3 | 6.4 |
| u and v packed in one register; every texture 64 × 64; tables in IWRAM | 13.3 | 7.2 |
| Coverage lists in IWRAM; node occlusion culling; projected vertices cached | 13.4 | 7.3 |
| Affine texturing for faces where it is within 1 pixel of exact | 13.9 | 7.9 |
| Converter merges coplanar same-texture faces (857 → 610) | 15.6 | 9.1 |
| Span counters off the hot path; affine threshold 2 pixels | 17.0 | 9.6 |
| Converter drops collinear vertices (3,512 → 2,375 face vertices); frustum planes a node is wholly inside go untested below it; edges stored as 16-bit columns | 17.5 | 10.6 |
| Per-face work for bigger maps (WALK.md): covered rectangles skip their edges; 32-bit transform; profiling checks compiled out; the perspective span in ARM | 19.7 | 12.2 |

The affine faces and the face merging leave the picture unchanged to the eye (checked
frame by frame against the exact renderer). Dropping the collinear vertices changes the polygons'
edges in 25 pixels over all 192 benchmark frames. It also changes which three vertices an affine
face's texture fit goes through, which moves about 0.2% of pixels by a texel.

## How it works

**Converter** (`tools/convert.py`, Python with numpy and Pillow). It takes the BSP and its WAD and
writes one 177 KB blob that the ROM reads in place:

- planes, nodes, leaves and vertices as the BSP has them
- faces, merged where they share a node, a texture and an edge and stay convex, without the
  collinear vertices the BSP leaves at T-junctions
- textures resampled to 64 texels a side, put on one global 256-colour palette, and tiled up
  to 64 × 64
- one light level per face (0–31) from its lightmap, and a 32-row colormap
- the PVS decompressed to one bit row per leaf
- the 64 benchmark cameras
- with `--fog START END`, a far plane and 16 fogged colormaps (see [WALK.md](WALK.md))

**Renderer** (`src/render.cpp`). It is integer only, so the PC build draws exactly the GBA's
pixels. On the GBA its hot code is ARM in IWRAM.

1. Find the camera's leaf and mark the leaves its PVS row sees.
2. Walk the BSP front to back, culling nodes against the frustum. A node is also skipped whole
   when its screen rectangle is already fully drawn.
3. Per face: transform, clip to the frustum, project, walk the edges into per-row bounds.
4. Per row: a sorted list of the runs not yet drawn. Each face fills only those, so no pixel is
   drawn twice. The frame ends when every row is full.
5. Texturing:
   - Faces whose depth hardly varies are affine: texture coordinates are fitted through three
     vertices, and a span costs two multiply-adds before its pixel loop.
   - The rest are perspective-correct: exact every 16 pixels with one table reciprocal, linear
     in between.
   - Texel and light come through the colormap, and each pixel is written as a 16-bit pair.
6. With fog:
   - A far plane cuts the view.
   - Colormaps from ROM fog what lies toward it, a face or a 16-pixel segment at a time.
   - What nothing covers is the fog's colour; without fog it is black.

**ROM** (`src/main_gba.cpp`). It uses mode 4, page-flipped. The half-rows view uses BG2's affine
scaling to show each row twice. At boot the ROM benchmarks all three views, logs to mGBA's debug
console and shows the results on screen. After that it is a free-flying camera.

## Build and run

Needs `arm-none-eabi-gcc` (devkitARM's, or a distribution's `gcc-arm-none-eabi` with
`libnewlib-arm-none-eabi`), Python 3 with numpy and Pillow, and a host C++ compiler. For
`make bench`, it also needs libmgba with its headers (`libmgba-dev` on Debian and Ubuntu).

```sh
cd gba
make          # build/wanderyn.gba and build/native
make bench    # run the ROM headless in mGBA: per-camera timings, summaries, screenshots
make shots    # render every camera on the PC into build/shots.png
make buckets  # the benchmark again, with where each frame's cycles go (a slower build)
make profile  # PC samples of the half-rows renders that miss 15 fps, by function and line
```

**On a real GBA or Game Boy Micro**, the header needs the Nintendo logo, which the hardware
checks. The Makefile runs devkitPro's `gbafix` when it is on `PATH`; otherwise the ROM only boots
in emulators. Copy `build/wanderyn.gba` to the flash cart. The on-screen benchmark runs at boot;
press Start in flight to run it again. Real hardware is the measurement that counts: mGBA's
timing is a model.

| Input | In flight |
|---|---|
| D-pad up / down | forward / back |
| D-pad left / right | turn |
| L / R | strafe |
| A / B | rise / sink |
| Select + up / down | look up / down |
| Select + L / R | change view: full, status bar, half rows |
| Start | run the benchmark again |

## Files

| Path | What |
|---|---|
| `tools/convert.py` | BSP + WAD to the map blob |
| `tools/gen_tables.py` | sine and reciprocal tables |
| `tools/gbaheader.py` | header title and checksum, for emulators |
| `tools/contact_sheet.py` | tiles frames into one PNG |
| `tools/path_gif.py`, `native/path_render.cpp` | a GIF of walking a line through a map, at the frame rate mGBA times for each frame |
| `src/render.cpp`, `render.h`, `map.h` | the renderer and the blob's layout |
| `src/span_arm.s` | the perspective span in ARM (the C in render.cpp draws the same, on the PC) |
| `src/main_gba.cpp`, `hud.cpp` | the ROM: benchmark, flight (`flight.h`), text |
| `src/crt0.s`, `gba.ld`, `mapdata.S` | start-up, memory map, the blob in ROM |
| `native/main.cpp` | the renderer on a PC, writing frames |
| `harness/mgba_bench.c` | runs the ROM in libmgba and collects its log, frames and PC samples |
| `src/gba.h` | registers, timers, mGBA's log and the stack check |
| `src/physics_bench.cpp`, `fixed16_gba.*` | spike 0c, hop on the ARM7: see [PHYSICS.md](PHYSICS.md) |
| `src/hull_blob.h`, `trace_bench.cpp`, `tools/convert_hulls.py`, `trace_check.cpp` | spike 0b, the BSP hull trace in fixed point: see [TRACE.md](TRACE.md) |
| `tools/ground.py`, `src/ground.cpp`, `ground.h`, `ground_arm.s` | the island's ground: from the terrain mesh to the blob, and the column renderer (ARM loops in `ground_arm.s`): see [ISLAND.md](ISLAND.md) |
| `src/ground_trace.h` | a box's sweep over the ground, as hop-godot's heightfield hull, for pmove and lite |
| `tools/grow_ground.cpp` | bakes the floor each hull walks on into the blob, with the same hull code |
| `src/lite_world.h`, `lite_bench.cpp` | the level (hop-godot's lite traceables, given this map), and the player, in a `hop::lite` world: see [PHYSICS.md](PHYSICS.md) |
| `src/walk_script.h`, `walk_main.cpp`, `screen.h`, `walkdata.S` | walking a map (the cathedral, or a Wizard Wars map): renderer, trace and player move in one frame, the move (pmove-godot's `src/pmove.h`) traced through hop::lite (its `src/pmove_lite.h`, and `lite_world.h`): see [WALK.md](WALK.md) |
| `src/flight.h` | turning, looking and flying, shared by the renderer ROM, the walk ROM and the fx-CG50 port (`../cg50`) |
| `src/walk_player.h` | the player's world (level, lite world, tick, the eye between ticks), shared by the walk ROM, `walk_host` and the fx-CG50 port |
| `src/host_file.h` | reading a file on the PC, for the native renderers, `walk_host`, the map tools and the fx-CG50 simulator |
| `maps.mk` | the maps' sources and the island's sky, fog and convert options, included here and by `../cg50/Makefile` |
| `.clang-format` | hop's, unchanged |

Style: the C++ follows [hop](https://github.com/alanfischer/hop)'s conventions: lowercase names
for types, constants and enumerators (with a shared prefix, as `prof_span`), `static_cast` and
`reinterpret_cast` rather than C casts, and hop's `.clang-format` (tabs, `T * p`, 120 columns, no
blocks on one line). Macros stay upper case. The fixed-point values are plain `int32_t` with their
format in a comment, as in hop's own hot code (`.raw`). That `.clang-format` needs clang-format 20
or newer (`pip install clang-format` has one); Ubuntu 24.04's 18 rejects it.

Memory: IWRAM holds 27 KB of hot code and data plus a stack (2.5 KB used of 4 KB at the least),
with 280 bytes of the code and data region to spare. The island's ground renderer
([ISLAND.md](ISLAND.md)) takes about 700 bytes of it, in every ROM. The walk ROM, which adds the
trace and the player move, has 20 bytes to spare: see [WALK.md](WALK.md). EWRAM holds
228 KB:
- textures, copied there if they fit in 96 KB, else read from ROM;
- the cache of transformed vertices: 4,096 slots, each taken by vertex index modulo 4,096, so a
  map may have any number of vertices;
- the per-frame stamps, sized for every Wizard Wars map;
- buffers.

The ROM is 256 KB.

## Next steps

1. **Run it on a Micro.** The ROM benchmarks itself on screen, so a flash cart gives the real
   numbers. mGBA models wait states and prefetch, but not perfectly.
2. **Widen the margin, and close the gap on the other views.** Candidates, roughly by
   expected gain:
   - Write the span setup and the coverage update in hand-scheduled ARM assembly. Together
     they are the largest overhead.
   - Make the per-vertex path cheaper: 32-bit outcodes, and a vertex cache laid out for 32-bit
     reads.
   - Merge faces across the node boundaries where that is safe.

   Tried and dropped: culling each face by a precomputed bounding box, against the frustum and
   against coverage, before transforming it. The box tests cost as much as the work they save.
3. **Decide the view.** The half-rows view passes today. A 32-row status bar, as most GBA
   shooters have, pays for about a fifth of the frame.
4. **The island** ([ISLAND.md](ISLAND.md)) draws its buildings with this renderer and its
   ground with a second, column renderer that fills what the buildings leave. The half-rows view
   passes: median 26.1 fps, 60 of 64 positions at 15 fps or more. The player walks on the
   ground too. What it still needs:
   - Speed in the fort, where the buildings alone cost 720K cycles a frame.
   - Hills that hide buildings.
   - The soldiers, items and trees as sprites.
   - A look at the steep shores, which are walls to pmove.
   - IWRAM room to grow.
5. **The other spikes** both pass:
   - **0b, the hull trace in fixed16** ([TRACE.md](TRACE.md)): hop-godot's own trace, templated
     on the scalar, takes 4,574 cycles a trace on average, with the same outcome and plane as
     the game's `double` trace on every one of 4,000 traces.
   - **0c, hop on the ARM7** ([PHYSICS.md](PHYSICS.md)): the full simulator takes 12% of the
     CPU at 20 Hz on the mean, against a 20% budget. Its worst ticks still miss. The game's path
     is `hop::lite`, with the level as its traceable. The player is a body in it and walks
     through it, so creatures and the player meet. Ten bodies and the player take 32% on the
     cathedral and 41% on the island, over budget until resting bodies sleep.

   **All three together** ([WALK.md](WALK.md)): a player walking the cathedral through GoldSrc's
   player move takes 3.6% of the CPU, at 6.5 traces a tick. The half-rows view keeps every frame
   at 15 fps or more with the walk running. Wizard Wars' ww_chasm walks as cheaply, but its open
   ground draws too slowly: 72% of half-rows frames reach 15 fps.
