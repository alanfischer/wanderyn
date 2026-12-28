# The island: ground by columns, buildings by BSP

> Notes from the spikes, with the numbers as they were measured. The game ROM
> ([README.md](README.md)) builds on this work; the island's renderer ROM (`make island`, `island-
> bench`) and its harness have since been removed for it, and are in the git history before the
> game ROM.

The island is Wanderyn's outdoor map. Its buildings are a GoldSrc BSP, like the cathedral. Its
ground is not: it is a terrain mesh (`assets/models/maps/terrain.glb`) with a colour texture. The
GBA draws the two with two renderers into one frame:
- The BSP renderer draws the buildings first, as it draws the cathedral.
- A column renderer then fills every pixel the buildings left with ground, and the rest with sky.

The player walks on both. pmove's trace stops at whichever it meets first: the BSP's hull or the
ground's heightfield.

![mGBA frames of the island, half-rows view: the first 16 of the 64 benchmark positions](docs/island.png)

## Results

The renderer ROM's benchmark (`make island-bench`) has 64 positions:
- position 0 is the player start;
- the other 63 are random spots on the island's land, away from the shore, at eye height and
  facing a random way.

Fog runs from 1,000 to 2,000 units, with the far plane at 2,000. The island is about 8,000 units
across.

| View | Median | 90% of positions at least | Worst | Positions at 15+ fps |
|---|---|---|---|---|
| Full screen, 120 × 160 | 21.5 fps | 12.5 fps | 8.9 fps | 49 / 64 |
| Status bar of 32 rows, 120 × 128 | 23.0 fps | 13.4 fps | 9.7 fps | 53 / 64 |
| Half the rows, 120 × 80 | 26.1 fps | 16.2 fps | 11.8 fps | **60 / 64: passes** |

The pass mark is the plan's: 15 fps in 90% of positions, so 58 of 64. The cathedral's half-rows
view still runs at a median of 34.0 fps (63 / 64). Its frames on the PC are unchanged, pixel for
pixel.

The ground's pass costs about 310K cycles a frame in the half-rows view, against a 1,118K budget
at 15 fps. That is 45% of the island's frame; the buildings take the rest.

### What got it here (half-rows view)

| Step | Median | At 15+ |
|---|---|---|
| Island BSP alone, sky box drawn as faces, before any ground | 36.3 | 56 / 64 |
| First working build: BSP, then the ground in C into what it left | 21.3 | 55 / 64 |
| Past 512 units, one ground sample for each pair of columns | 22.7 | 57 / 64 |
| Sky filled by DMA above the ground's highest row; pairs from 256 units | 24.1 | 58 / 64 |
| The two sample loops in ARM, in IWRAM | 26.4 | 60 / 64 |
| One drawing path shared by the loops' two unrolled halves, to fit the walk ROM | 26.1 | 60 / 64 |

### Walking (`make walk-bench WALK_MAP=island`)

The walk is WALK.md's: one minute of a scripted wanderer, then half a minute per view in real
time with frames between ticks. The GBA and the PC agree bit for bit.

The wanderer starts at camera 1, on flat land in the west of the island. The player start is on a
steep shore at the south tip, and from there the walk goes into the sea and stays there. On the
island the wanderer also:
- turns back when the ground 64 units ahead is below the water's level, or when it is swimming;
- turns away when it is stuck in the air (see the steep slopes, below).

Over the minute:
- 759 ticks on the ground, 262 in water, 179 in the air;
- it crosses the fort in the west, then the southern half of the island eastward;
- it goes into the sea off the east coast and ends there, swimming.

| Measure | Island | Cathedral |
|---|---|---|
| A tick, mean (median, 90%, worst) | 52,758 (36,561; 103,511; 216,375) cycles | 29,424 cycles |
| CPU at 20 Hz, mean | 6.3% | 3.5% |
| Traces a tick | 5.2, at 10,158 cycles each | 6.5, at 4,515 cycles each |

The replayed half minute is spent inside the fort, the island's heaviest place to draw. Walls and
watchtowers stand all round, so the buildings cost far more there than at the benchmark's random
spots:

| View | Mean | Frames at 15+ fps | Render cycles a frame | Ground's share |
|---|---|---|---|---|
| Full screen | 10.6 fps | 26% | 1,339K | 283K |
| Status bar | 11.5 fps | 34% | 1,193K | 241K |
| Half rows | 14.3 fps | 56% | 943K | 221K |

So the fort's BSP, at about 720K cycles a frame, is the island's next bottleneck, not the ground.

## How it works

### The converter (`../extern/lite-godot/tools/convert.py --ground`, `../extern/lite-godot/tools/ground.py`)

- **The mesh.** `ground.py` reads the terrain mesh and its texture from the glb. It samples them
  on a 256 × 256 grid over the island's ±4,064 units: cells of 31.9 units.
- **Coordinates.** Map x is mesh x / 0.025, and map y is −mesh z / 0.025. The height is
  (mesh y × 3.8 + 2.8) × 40 units, which puts the map's soldiers and items on the ground.
- **Light.** Each cell's colour is lit once, offline, by the map's `light_environment` sun:
  0.55 + 0.6 × Lambert.
- **Water.** Below −5 m (−200 units) is water. Those cells are flat at the water's level, in
  one colour.
- **The margin.** A margin of 128 cells of water goes round the island, so the far plane never
  reaches the grid's edge. The grid is 512 × 512.
- **Colour and palette.** The colours join the BSP's textures in the one 256-colour palette. A
  cell is a 16-bit word: colour index, and height in 8-bit steps.
- **Undrawn.** Palette index 0 is kept for "undrawn": nothing in the textures or the ground maps
  to it, and on screen it is black.
- **The seabed.** The true height under the water, for walking, is in the hulls' grids (below).
- **Sky.** With ground, the map's sky faces are dropped. The sky's colour, the fog's too, is
  `--sky-rgb`. With `--panorama`, the sky is a picture all the way round, 512 × 128, 80 KB
  (`../extern/lite-godot/tools/sky.py`): clouds, on that colour at the horizon and `--sky-top`
  overhead. 24 of the palette's colours are kept for it, which costs the map's own
  next to nothing.
- **Cameras.** The benchmark's cameras go on land spots from the grid.

The blob's ground section, with the hulls' grids, is 1.2 MB.

### The renderer (`../extern/lite-godot/src/ground.cpp`, `../extern/lite-godot/gba/ground_arm.s`)

- **BSP first.** The BSP renderer runs as before, except that it leaves its gaps at 0 rather
  than filling them with fog.
- **Lines of constant depth.** The ground marches front to back over lines of constant depth. A
  line at depth z crosses the 120 columns' rays at even steps, so each sample is two adds from
  the last.
- **Step sizes.** The lines start at 16 units, and are z / 12 apart (z / 6 from 256 units on), at
  least 4. They stop at the far plane: 44 lines a frame.
- **Drawing a column.** Each column keeps the highest row it has drawn so far. A sample that
  projects higher draws the column up to its row, in its colour through the colormap row of its
  fog. The ground hides itself this way, with no depth test. A pixel is drawn if it is still 0,
  or a building's that is farther (`renderer::near_w`). Lines near the camera that are all below
  the view, by the highest ground round it, are skipped.
- **Pairs of columns.** From 128 units on, one sample serves a pair of columns, written as one
  16-bit store.
- **Sky.** Above the ground's highest row, the remaining 0s become sky, filled by DMA a run at a
  time while it is one colour, as it is by the horizon. Above that each pixel is a lookup in the
  picture, its row by the screen's row and its column by the screen's column and the way the camera
  faces. Over 112 views of the island, that takes 2.2 ms a frame on average in the half-rows view. The picture turns with the world's clock (`--sky-drift`), so the clouds drift.
- **Pitch.** On a map with ground, looking up and down is a shear: the horizon moves up and down
  the screen. Upright things stay upright, which a column renderer needs. The BSP renderer
  shears to match.
- **Memory.** The two sample loops, one column at a time and one pair at a time, are ARM in
  IWRAM. The grid is read from ROM: mGBA times a random ROM read at about one cycle more than an
  EWRAM read, so copying it buys nothing.

### Walking (`../extern/lite-godot/src/ground_trace.h`, `../extern/lite-godot/src/lite_world.h`, pmove-godot's `src/pmove.h`)

- **The surface.** The walkable surface is the seabed grid, its points at the cells' centres,
  each cell two triangles split along (i, j)-(i+1, j+1). The cells are 32 units, twice a
  player's half width.
- **The sweep.** hop-godot's heightfield hull (`src/hop_heightfield_hull.h` there), the code the
  game traces its terrain with on the PC, in fixed16. A box is swept as its centre over its hull's
  grid: the floor grown by the hull's footprint, so the box stands on the highest floor under it
  and never sinks into a slope. `../extern/lite-godot/tools/grow_ground.cpp` bakes a grid for each hull into the blob,
  with the same header: hull 0's is the floor itself, for points; hull 1's (and 3's), a player's
  16-unit half width, two points a cell; hull 2's, 32 units, one point a cell. Heights are exact
  whole steps of the floor's step over the points a cell, 719 KB of ROM for the three.
- **What it costs.** About what the old point sweep did: 6,538 cycles a sweep on average (6,603
  median, 10,604 worst), against hop's triangle box at 399,867 (`make hf-bench`). The two agree on
  hit or miss in 399 of 400 moves, with the same fractions.
- **How close.** Dropped on 20,000 spots, a player's box never ends below the highest floor under
  it; it ends 0.07 units above it on average and 2.4 at worst, where two slopes meet under it.
  Hull 2's, a point a cell, ends up to 14 units above.
- **Combining with the BSP.** The level (hop-godot's `src/hop_lite_level.h`, wired up in
  `../extern/lite-godot/src/lite_world.h`; pmove traces through it by way of hop::lite) takes the ground's hit on the grid of the hull the box picks, hull 1's for the
  player and hull 0's for a probe, when it comes first. Below the water's level is water, so
  pmove swims.

## Limits

- **Hills hide buildings by 4 x 4 pixels.** The ground draws over a building it is nearer than by
  about a cell, by a byte of depth for each 4 x 4 pixels (`renderer::near_w`), the last face
  drawn there. A building within 96 units always shows.
- **No sprites yet.** The soldiers, items and trees aren't drawn.
- **Steep shores.** A slope steeper than 45° is a wall to pmove, as in GoldSrc, and much of the
  island's shore is that steep at this grid's 32-unit spacing:
  - A swimmer can rarely climb out: the climb-out needs a lip below head height, and a steep
    shore has none.
  - A walker can wedge in a steep gully, in the air with nowhere to slide.

  The game's own physics may treat these slopes differently. This needs checking against it.
- **IWRAM is nearly full.** The ground's loops and state take about 700 bytes of IWRAM in every
  ROM that links the renderer:
  - 280 bytes are left in the renderer ROMs (the cathedral and the island);
  - 20 bytes are left in the walk ROMs.

  The time-by-stage build (`make buckets`) no longer fits: it is 452 bytes over. `make profile`
  (PC samples) still works. The ground's pass is timed in every build instead, from the cycle
  counter (`ground_cycles` in the log).
- **mGBA's timing is a model.** The numbers need a real GBA, as the cathedral's do.

## Build and run

```
make island                                   # build/island.gba
make island-bench                             # the 64 positions in mGBA, all three views
make island-shots                             # the same frames from the PC renderer
make walk-bench WALK_MAP=island               # walk in mGBA, then on the PC; compare
```

`ISLAND_FOG="START END"` and `ISLAND_SKY="R G B"` override the fog and sky,
and `ISLAND_SKY_ARGS=` makes the sky one flat colour.
