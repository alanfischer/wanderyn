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
| Full screen | 120 × 160 (double-wide pixels) | 17.0 fps | 9.6 fps | 6.5 fps | 37 / 64 |
| Status bar of 32 rows | 120 × 128 | 19.9 fps | 10.5 fps | 7.1 fps | 43 / 64 |
| Half the rows, each shown twice | 120 × 80 | 29.0 fps | 13.9 fps | 9.7 fps | 54 / 64 |

**None of the three passes yet. The half-rows view is close**: 54 of 64 positions are at 15 fps or
more, and passing needs 58. On the full screen, most views run at 15 fps or more, but the open
nave with its pillars drops to 7–10 fps.

### Where the time goes

Over all 64 positions in the full view (profiled run):

| Part | Share |
|---|---|
| Filling spans (texels, colormap, stores, and the divide every 16 pixels) | 59% |
| Finding each row's undrawn runs (the coverage lists) | 17% |
| Transforming, clipping and projecting faces | 11% |
| The BSP walk, frustum and occlusion tests | 5% |
| Edge walking | 4% |
| Texture gradient setup | 3% |

The pixel loop itself is near the floor: about 16 cycles a pixel, roughly 310K cycles for a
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

The affine faces and the face merging leave the picture unchanged to the eye (checked
frame by frame against the exact renderer).

## How it works

**Converter** (`tools/convert.py`, Python with numpy and Pillow). It takes the BSP and its WAD and
writes one 177 KB blob that the ROM reads in place:

- planes, nodes, leaves and vertices as the BSP has them
- faces, merged where they share a node, a texture and an edge and stay convex
- textures resampled to 64 texels a side, put on one global 256-colour palette, and tiled up
  to 64 × 64
- one light level per face (0–31) from its lightmap, and a 32-row colormap
- the PVS decompressed to one bit row per leaf
- the 64 benchmark cameras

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
| `src/render.cpp`, `render.h`, `map.h` | the renderer and the blob's layout |
| `src/main_gba.cpp`, `hud.cpp` | the ROM: benchmark, flight, text |
| `src/crt0.s`, `gba.ld`, `mapdata.s` | start-up, memory map, the blob in ROM |
| `native/main.cpp` | the renderer on a PC, writing frames |
| `harness/mgba_bench.c` | runs the ROM in libmgba and collects its log, frames and PC samples |
| `src/gba.h` | registers, timers, mGBA's log and the stack check |
| `src/physics_bench.cpp`, `fixed16_gba.*` | spike 0c, hop on the ARM7: see [PHYSICS.md](PHYSICS.md) |
| `src/hull_blob.h`, `trace_bench.cpp`, `tools/convert_hulls.py`, `trace_check.cpp` | spike 0b, the BSP hull trace in fixed point: see [TRACE.md](TRACE.md) |
| `.clang-format` | hop's, unchanged |

Style: the C++ follows [hop](https://github.com/alanfischer/hop)'s conventions: lowercase names
for types, constants and enumerators (with a shared prefix, as `prof_span`), `static_cast` and
`reinterpret_cast` rather than C casts, and hop's `.clang-format` (tabs, `T * p`, 120 columns, no
blocks on one line). Macros stay upper case. The fixed-point values are plain `int32_t` with their
format in a comment, as in hop's own hot code (`.raw`). That `.clang-format` needs clang-format 20
or newer (`pip install clang-format` has one); Ubuntu 24.04's 18 rejects it.

Memory: IWRAM holds 27 KB of hot code and data plus a stack (3 KB used of 4.4 KB). EWRAM holds
211 KB: textures, the vertex cache (sized for 4,096 vertices, far more than this map needs) and
buffers. The ROM is 216 KB.

## Next steps

1. **Run it on a Micro.** The ROM benchmarks itself on screen, so a flash cart gives the real
   numbers. mGBA models wait states and prefetch, but not perfectly.
2. **Close the gap on the slow views.** Candidates, roughly by expected gain:
   - Write the span setup and the coverage update in hand-scheduled ARM assembly. Together
     they are the largest overhead.
   - Make the per-vertex path cheaper: 32-bit outcodes, and a vertex cache laid out for 32-bit
     reads.
   - Cull faces by a precomputed bounding box against coverage before transforming them.
   - Simplify geometry further in the converter: drop collinear vertices, and merge across
     the node boundaries where that is safe.
3. **Decide the view.** The half-rows view is nearly there today. A 32-row status bar, as most
   GBA shooters have, pays for about a fifth of the frame.
4. **The island** needs a second renderer: its ground is a 128 × 128 heightmap, not BSP
   geometry. That would be a column-based height-field renderer, with the BSP buildings drawn
   into the same coverage lists.
5. **The other spikes** both pass:
   - **0b, the hull trace in fixed16** ([TRACE.md](TRACE.md)): hop-godot's own trace, templated
     on the scalar, takes 4,574 cycles a trace on average, with the same outcome and plane as
     the game's `double` trace on every one of 4,000 traces.
   - **0c, hop on the ARM7** ([PHYSICS.md](PHYSICS.md)): the full simulator takes 12% of the
     CPU at 20 Hz on the mean, against a 20% budget. Its worst ticks still miss.
