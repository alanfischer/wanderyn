# Walking a map: renderer, trace and player move in one frame

> Notes from the spikes, with the numbers as they were measured. The game ROM
> ([README.md](README.md)) builds on this work; the walk ROM (`make walk`, `walk-bench`) and its
> harness have since been removed for it, and are in the git history before the game ROM.

This is the first step of the GBA port plan's Phase 2 (`wizardwars/plans/gba_port.md`), whose exit is
"one player runs, jumps and casts around ww_2fort on a real Micro". It puts the three spikes into one
ROM:
- the renderer (0a, [README.md](README.md));
- the hull trace in fixed16 (0b, [TRACE.md](TRACE.md));
- a player moved through that trace by GoldSrc's player move, ported to fixed16 (pmove-godot's
  `src/pmove.h`), its traces going through a hop::lite simulator (its `src/pmove_world.h`) whose
  traceable is the level
  (`../extern/lite-godot/src/lite_world.h`).

The D-pad drives the player, and the frame draws what they see.

It runs in Wanderyn's cathedral and in Wizard Wars' **ww_chasm** (see [Wizard Wars' maps](#wizard-wars-maps-ww_chasm)).

It answers two questions. **Do the budgets add up** when the walk and the drawing share the frame?
And **how many traces does a walking player really make** in a tick?

## Verdict

- **The walk is cheap, on both maps.** In the cathedral a tick takes **43,779 cycles** on average
  (2.6 ms), which is **5.2% of the CPU** at 20 ticks a second. The worst tick takes 122,384 cycles
  (7.3 ms). In ww_chasm a tick averages 46,674 cycles (5.6%), and the worst takes 168,755.
  - These are through hop::lite. When pmove traced the hulls directly, a tick took 29,930 in the
    cathedral (3.6%) and 30,768 in ww_chasm: lite's query, the conversions to metres and back,
    and the player's side of each trace add about half again ([PHYSICS.md](PHYSICS.md)).
- **It makes 5 to 6.5 traces a tick on average**:
  - In the cathedral the average is 6.5, the median 9 and the worst 13. In ww_chasm the average is
    4.9 (median 3, worst 14), because its open slopes stop the player less than the cathedral's
    walls do.
  - TRACE.md estimated 6 to 10.
  - A tick is nearly **all trace**. Dividing a tick by its traces gives 7,010 cycles in the
    cathedral, against 0b's 4,574 for a hull trace alone; the rest is lite's side of it, and the
    water check, one point test a tick. In ww_chasm, whose hull tree is deeper, it is 8,891.
    (Tracing the hulls directly, the two were 4,592 and 6,311.)
- **In the cathedral the frame stays the renderer's.** Played in real time, the walk takes 34K to
  53K cycles of each frame. The drawing takes 453K to 802K, on average for each view. With the walk
  running:

  | View | Pixels drawn | Mean fps | Median | 90% of frames at least | Frames at 15+ fps |
  |---|---|---|---|---|---|
  | Full screen | 120 × 160 | 16.7 | 19.9 | 11.9 | 89% |
  | Status bar of 32 rows | 120 × 128 | 20.3 | 19.9 | 14.9 | 98% |
  | Half the rows, each shown twice | 120 × 80 | 26.1 | 29.9 | 19.9 | **100%** |

  Every frame of the half-rows view is at 15 fps or more. No tick was dropped in any view: the
  ticks keep to 20 Hz whatever the frame rate.
- **ww_chasm walks, but draws too slowly.** In the half-rows view, 74% of its frames are at 15 fps
  or more, and 90% are at 11.9 fps or more. The walk is not the problem; the drawing is (below).
- **The GBA and the PC agree bit for bit** over 1,200 ticks, on every map. `make walk-bench`
  checks this each time.

What the cathedral leaves for the rest of a game, in the half-rows view at 15 fps:
- A frame has 1,123,584 cycles: four vertical blanks.
- The drawing takes 451K of them on average, and even the slowest frames on the route fit.
- Each further walking body would cost about 5.4% of the CPU, as the player does. So the player
  and three creatures, walking, would take about 22%.

## How it was measured

The ROM runs one scripted minute of play twice.

**First, timed back to back:** 1,200 ticks, each timed with the GBA's timers, with the traces it
made. It hashes the player after every tick. `walk_host` runs the same ticks on the PC and must give
the same hash.

**Then in real time, once per view:** 600 ticks are run at 20 Hz on the GBA's clock. A frame is drawn
between ticks as fast as it goes, with the camera placed between the last two ticks' positions.
Frames are timed flip to flip, so they include the wait for the vertical blank. A frame that takes
longer than three ticks drops the rest; the log counts them.

The script is a wanderer:
- It starts at the map's player start. On the island it starts on land instead, and turns back
  at the shore: see [ISLAND.md](ISLAND.md).
- It walks and sprints, turns when something stops it (walking or swimming), and now and then
  strafes or jumps.
- It reads only the player's own state, so the same ticks come out however the frames fall.

Over the minute it covers about 800 × 1,000 units of the cathedral's floor, and 2,700 × 1,500 units of
ww_chasm. The log counts the ticks spent on the ground, in water and in the air:
- the cathedral: 927 on the ground, 273 in the air;
- ww_chasm: 890 on the ground, 310 in the air.

These are mGBA's cycle counts, with cart wait states as carts run them (3/1, prefetch on). The code
is ARM at -O3 from ROM, as in spike 0b. Only the divide and the renderer's hot loops are in IWRAM.

## The player move

pmove-godot's `src/pmove.h` (in `extern/pmove-godot`, shared with Wizard Wars) is GoldSrc's
`PM_PlayerMove` (pm_shared.c) for a player walking and in the air, in hop's `fixed16`: the
library's GDScript walk, which the game runs, in integers.

**It knows nothing of the level.** pmove asks a world to trace the player's box, to probe with a
point, and whether a point is in water. The world is hop's: pmove-godot's `pmove_world::world`
(`extern/pmove-godot/src/pmove_world.h`), over a `hop::lite` simulator (or full hop's, the same calls)
whose traceable is the level (`../extern/lite-godot/src/lite_world.h`: hop-godot's lite traceables
for the hulls, and on the island the ground), with the player a body in it. So creatures and crates in that world block
the player as the walls do ([PHYSICS.md](PHYSICS.md)). In the walk ROM the player's is the only
body. lite never reports GoldSrc's `allsolid`: a trace that starts in something and moves along or
off it is not stopped by it, and one that moves further in stops at once with the way out as its
normal. So pmove has no stuck case.

The pieces:
- the ground check;
- friction;
- ground and air acceleration;
- `PM_FlyMove`'s slide, along up to four planes, along the crease of two, or stopping in a corner;
- `PM_WalkMove`'s step up, kept when it gets further than the plain slide;
- pmove-godot's step down, which keeps a player on stairs and ramps on the ground.

**Swimming is pmove-godot's** (`ladder_water.gd`), as the game has it:
- **When it swims:** waist deep in water, slime or lava (the map's point hull, hull 0, says which;
  on the island, below the ground's water level), the player swims.
- **The swim:** water drag, then acceleration toward the wish at 200 units a second. Jump swims
  up, and there is no gravity.
- **Climbing out:** swimming into a bank whose lip is below head height launches the player up
  and over it. A probe ahead at 36 units above the feet must hit the bank, and one at 72 must
  not.

ww_chasm needed it. A player who falls into its river without swimming sinks into the riverbed's V and
can never leave. GoldSrc would have them swim.

The speeds are Wanderyn's player's (`scripts/player.gd`, set by `walk_script::player_config`; pmove's
defaults are Half-Life's), at 40 map units to the metre:
- walk at 200 units a second and sprint at 400;
- jump at 240;
- gravity of 588.

Left out for now: ducking, ladders, movers and edge friction.

**The player is GoldSrc's hull 1**, the standing player: a 32 × 32 × 72 box, with the eye 64
above the floor. Wizard Wars' player is this size: a capsule 0.4 m in radius and 1.8 m tall, with
the eye at 1.6 m. Wanderyn's player has been made the same size (it was 0.55 m by 2.5 m, with the
eye at 2.2 m). So the GBA collides with the maps' own compiled hull, as GoldSrc did.

**Fixed16 and velocities.** Q16.16 holds up to 32,767. So the product of two velocities overflows past
181 units a second, a walk's pace. `fly_move` compares the slid velocity with the one it started
with, and did this in fixed16. When it overflowed, the slide stopped dead after its first plane,
and the player stuck to walls. That comparison is now a 64-bit dot product. The others are safe:
- every other dot product has a unit normal or direction on one side;
- the friction's speed is an exact 64-bit length;
- the step comparison squares one tick's travel, which the velocity cap keeps under 100 units an axis.

## Wizard Wars' maps: ww_chasm

`make walk-bench WALK_MAP=ww_chasm WW=<wizardwars checkout>` builds the walk ROM for any Wizard Wars
map. ww_chasm is a big outdoor map: a river in a canyon under a stormy sky. Its size against the
cathedral's:

| | Faces (merged) | Vertices | Nodes | Leaves | Textures | Blob | Hulls |
|---|---|---|---|---|---|---|---|
| Cathedral | 610 | 1,213 | 389 | 158 | 18 (72 KB) | 171 KB | 46 KB |
| ww_chasm | 9,982 | 15,853 | 5,733 | 3,769 | 45 (180 KB) | 3.1 MB | 618 KB |

The ROM is 3.8 MB, half of it the PVS, which the converter unpacks so the GBA never runs its RLE.

**What it took.**

The converter:
- **Several WADs:** it reads them in order; Wizard Wars' textures are in `ww_wad.wad` and
  `ww_base.wad`.
- **The PVS rows:** each row is as long as the world's own leaves. The brush entities' leaves come
  after them, and reading them overran the data.
- **Texture sizes:** a side that isn't a power of two (48, 80, 96 or 160) is resampled to the
  nearest power of two, with the face's texture axes scaled to match. The GBA wraps texels with a
  mask.
- **The sky:** faces textured `sky` draw in one flat colour at full brightness: the average of
  the map's skybox (`--sky`). Their texture becomes that colour, and a flag on the face has the
  renderer always draw them with its cheap affine spans, which are exact on a flat texture.
- **The cameras:** these come from the game's baked bot waypoints (`--waypoints`), places a player
  can reach. On an open map, the old random spots over floors were mostly mountain tops.
- **The start:** the start is the first team spawn. ww_chasm's `info_player_start` is a leftover
  point over the river.

The renderer:
- **Vertices:** its cache of transformed vertices has 4,096 slots. A vertex goes in the slot its
  index picks, modulo 4,096, and carries its index, so a map can have any number of vertices.
  ww_chasm's 15,853 would have needed 380 KB.
- **Stamps:** its "seen this frame" stamps are a byte each, cleared every 255 frames. Its limits
  are sized for every Wizard Wars map; the largest, ww_varrock, has 10,174 nodes.
- **Textures:** they are copied to RAM only if they fit. ww_chasm's are read from ROM, which costs
  a frame about 1.5%.

None of this changes the cathedral's pixels. Together it costs the cathedral's renderer bench 0.7%,
and its walk replay 0.5%. The half-rows view still passes at 61 of 64 positions. The full screen
loses one position that was on the edge, and passes at 38.

**How it walks.** The walk is as cheap as the cathedral's: 3.7% of the CPU. The traces cost more,
because ww_chasm's hull tree is deeper, but the open ground makes fewer of them.

An earlier run, started from the `info_player_start`, fell straight into the river. It swam for 806
of its 1,200 ticks, climbed out and in again, and the GBA and the PC agreed on every tick.

**How it draws.** With the walk running:

| View | Mean fps | Median | 90% of frames at least | Frames at 15+ fps | Ticks dropped |
|---|---|---|---|---|---|
| Full screen | 12.4 | 14.9 | 8.5 | 56% | 8 |
| Status bar | 13.8 | 14.9 | 10.0 | 64% | 4 |
| Half rows | 18.1 | 19.9 | 11.9 | 74% | 0 |

The renderer's own benchmark is harder, over 64 waypoints spread across the whole map:

| View | Median | 90% at least | Worst | At 15+ fps |
|---|---|---|---|---|
| Full screen | 10.2 fps | 6.4 | 5.6 | 17 / 64 |
| Status bar | 12.0 fps | 7.1 | 5.9 | 23 / 64 |
| Half rows | 14.7 fps | 8.5 | 7.2 | 30 / 64 |

(These include the cheaper per-face work below. Before it, the medians were 9.0, 10.8 and
13.1 fps, and 8, 19 and 28 positions were at 15 fps or more.)

The time goes to geometry, not pixels:
- At the median camera, ww_chasm walks 6 times the cathedral's leaves (276 against 43) and nodes
  (157 against 27), and tries 6 times the faces (142 against 24).
- Filling pixels takes 31% of a half-rows frame, against 57% in the cathedral.

Outdoors, the PVS lets most of the map through, and the terrain is many small faces. Ways to win
it back, for the next step:
- a far plane with fog: GBA shooters of the day hid their draw distance;
- merging the terrain's faces across nodes;
- a lighter BSP walk for leaves far away.

**A warning about the light:** ww_chasm looks dark. The light curve was tuned for the
cathedral's interior.

### Cheaper per-node work, measured

Three image-preserving changes to the BSP walk were tried on all three test maps, with the PC's
pixel hashes unchanged throughout. The test maps are the cathedral, ww_chasm's 64 waypoint
cameras and eight views of ww_2fort's bridge. Mean cycles a frame, against the renderer before:

| Change | Cathedral full | ww_chasm half | ww_2fort half | Kept |
|---|---|---|---|---|
| Axial planes' side test as one comparison (most node planes are axial) | 0.0% | overflowed the stack | 0.0% | no |
| No occlusion test at all | +0.5% | −3.9% | −0.4% | no |
| Occlusion test only where the subtree has 32 or more faces, and not inlined | −0.2% | −2.4% | −1.5% | **yes** |
| Frustum test in 32 bits, with a margin | 0.0% | −0.4% | +0.5% | no |

- **The occlusion test:**
  - It fails about 97% of the time and costs a few hundred cycles.
  - On 2fort's views of the fort wall it saves 10–20%; on the open bridge it costs 3–8%.
  - Gating it by subtree size keeps most of both.
- **The stack:** inlined into the recursive walk, the occlusion test nearly doubled each level's
  stack frame. Out of line, the renderer ROM's stack on ww_chasm drops from 4,376 bytes to 2,472.
- **Where the time goes:** the walk itself (side tests, frustum and occlusion tests) is about 15%
  of a bridge frame. The rest goes to the faces:
  - transform, clip and edges: about 40%;
  - coverage: 13%;
  - spans: 20%.
  - Half the faces the walk reaches draw nothing.
- **Next:** what remains to cut is per face, not per node.

### Cheaper per-face work, measured

Then the face pipeline, on the same three test maps. Mean cycles a frame, each change against
the one before it, in the order they were made:

| Change | Cathedral full | ww_chasm half | ww_2fort half | Pixels |
|---|---|---|---|---|
| A face whose screen rectangle is already drawn in every row skips its edges and coverage | −1.2% | −1.6% | −2.9% | same |
| The vertex's five clip tests written out (as a loop, the compiler kept a switch) | −0.5% | −1.5% | −1.7% | same |
| The vertex transform in 32 bits: the vertex in 1/16 units, less the camera's view position, once a frame | −0.2% | −0.3% | −0.9% | 0.007%, 0.46%, 0.06% changed |
| The gap list's shifts inline: GCC had made them calls to newlib's `memmove`, Thumb code in ROM | −0.7% | −0.8% | −1.7% | same |
| The texel row mask in a register, so ARM masks and shifts in one instruction | −0.9% | −0.4% | −0.1% | same |
| The profiling checks compiled out (`make buckets` has them): each hot path tested a flag | −4.8% | −4.2% | −5.2% | same |
| `tex_coord`'s shift is 32 to 41 in practice: the product's high word, shifted | −1.1% | −0.4% | −0.3% | same |
| The perspective span in ARM (`../extern/lite-godot/gba/span_arm.s`), with its C in ROM for the rare span it hands back | −3.6% | −1.1% | −0.7% | same |
| The row loop in its own function, out of `draw_face`'s registers | −0.6% | 0.0% | 0.0% | same |
| **All, with the per-node change above** | **−13.1%** | **−12.0%** | **−14.0%** | |

"Same" means the PC's pixel hashes are unchanged. The PC doesn't run the ARM span, so every frame
the GBA's benchmark renders was checked against the C version's instead: all identical. The 32-bit transform rounds
vertices to 1/16 of a unit, which moves texel edges by a pixel here and there. `convert.py`
refuses a map with a vertex beyond 4,096 units, where the sums would overflow.

Tried and dropped, each measured:
- A frustum test per face, before its vertices are transformed, from bounds in the blob: 0.7% to
  1.2% slower. Most of the vertices it would save are shared with faces that draw.
- Fetching each vertex once, not twice: slower, because faces wholly outside pay for positions
  they never use.
- The edge arrays in IWRAM: 0.6% to 0.9% faster, for 640 bytes of IWRAM. Not worth it while IWRAM
  is the scarce thing.
- The span's boundary pass split into three loops in C, and the last shift reused: slower or no
  better than the compiler's single loop.

The 2fort bridge, at 7.6 fps in the half-rows view (was 6.6), is still 2× short. The rest has to
come from drawing less: a far plane, and simpler distant geometry.

### ww_2fort: a far plane with fog

The bridge sees most of the map. A far plane stops drawing it; fog hides where the far plane cuts.

- **Converter.** `convert.py --fog START END` (map units) adds two sections to the blob, which is
  now version 2:
  - the fog's numbers;
  - 16 colormaps, each the 32 light rows seen through more fog (128 KB, in ROM). The last is all
    fog.

  The fog is the sky's colour, so sky faces and what lies past the far plane match. The palette
  is also fitted to texels part way into the fog, so the fogged rows have colours to land on.
  Walk builds of ww_2fort use `WALK_FOG ?= 400 800`; `WALK_FOG=` turns it off.
- **Far plane.** At END:
  - it is a sixth clip plane for faces and a fifth plane in the frustum test for nodes and leaves;
  - nothing past it draws;
  - what nothing covers is filled in the fog's colour, by DMA on the GBA, a run at a time.
- **Fog.** It is measured in 1/z, which is linear across a face on screen:
  - A face takes the fog level at its nearest and farthest vertices. Where the two match (most
    faces), it draws as before with that level's colormap, affine or perspective.
  - Where they differ, each 16-pixel segment of a span takes the fog at its far end, so a segment
    that reaches the far plane is all fog.
  - Most spans have the same fog at both ends and draw in one go. The rest are split where the
    fog changes, at the segment boundaries they would have had anyway, so the texels are the
    same.
- **Cost.** The ARM span (`span_arm.s`) is unchanged. In IWRAM there is only:
  - the far-plane tests;
  - the check of a span's two ends;
  - one out-of-line reciprocal, now shared by the clip, the occlusion test, the affine fit and
    the fog.

  The fog's setup and span splitting run from ROM. The fog costs 800 bytes of IWRAM: the
  renderer ROM has 992 to spare and the 2fort walk ROM 716. Without fog the pixels are unchanged
  on all three test maps. Each frame is 0.03–0.4% slower on the cathedral, 0.5–0.8% on
  ww_chasm and 0.8% on 2fort, mostly from the far-plane test in the vertex transform.

The eight bridge views. Mean cycles a frame, and median fps:

| Fog (start–end) | Full | Bar | Half rows | Half, against no fog |
|---|---|---|---|---|
| None | 2,605,887 (5.3) | 2,312,235 (5.8) | 1,826,083 (7.5) | |
| 600–1200 | 2,533,436 (6.2) | 2,226,324 (7.0) | 1,746,082 (9.3) | −4.4% |
| 500–1000 | 2,442,765 (6.5) | 2,127,034 (7.4) | 1,689,001 (9.5) | −7.5% |
| **400–800** | 1,974,609 (8.2) | 1,695,023 (9.2) | 1,358,250 (12.0) | **−25.6%** |
| 350–700 | 1,858,377 (8.9) | 1,589,230 (10.8) | 1,276,319 (13.1) | −30.1% |
| 300–600 | 1,770,420 (8.5) | 1,500,198 (11.1) | 1,230,802 (13.4) | −32.6% |

What this shows:
- Most of the gain comes below 1,000 units. That is where the bridge's two forts and the canyon
  walls drop out.
- At 800 units the enemy fort is fog from the middle of the bridge. At 600 so is most of the canyon.
- No distance reaches 15 fps. With the far plane at 600, a bridge view still costs about 1.2M
  cycles in the half-rows view. The spans are only a third of that. The rest is the renderer's
  own work on a big open map:
  - marking 350 PVS leaves: 110k;
  - walking 200 nodes: 270k;
  - 230 faces tried for 56 drawn: 360k. 85 of those faces lie wholly past the far plane, in
    leaves that reach across it.
  - coverage: 240k.

Walking across the bridge at 200 units a second makes this concrete. The walk starts in the
south canyon and ends at the north fort, 900 units in 4.6 s. Each frame was timed in mGBA and
held until the vertical blank after it is drawn, as the ROM page-flips. In the half-rows view:
- without fog the GBA shows 33 frames, 7.2 fps;
- with fog from 400 to 800, it shows 44, 9.6 fps.

The canyon end is the slowest part. `tools/path_gif.py` makes the GIF, side by side, and its
docstring gives the commands.

The walk bench's 2fort route keeps to the blue fort, where little is 400 units away. Its numbers
are the same with fog as without (73% of frames at 15+ fps full, 96% half rows), and the GBA and
PC still agree bit for bit.

## Fitting it in IWRAM

The renderer had already filled IWRAM. The walk ROM adds the trace, the player move and the walk's
own state, and it fits with 20 bytes to spare. That was 716 before the island's ground renderer
took about 700 ([ISLAND.md](ISLAND.md)), 1,520 before the fog took 800, and the cheaper per-face
work freed 1,280 before that. Making room took:

| Change | Freed (bytes) |
|---|---|
| Formatting the log with the HUD's own number routines, not `snprintf` (newlib's locale tables are IWRAM data) | 2,088 |
| Each routine in `fixed16_gba.s` in its own section, so the linker drops the ones a ROM doesn't call (the walk needs only the divide) | 388 |
| The hull headers (`hulls_`) in EWRAM: they are read once a trace | 112 |
| The renderer's clip buffers for 16 vertices, not 32 | 320 |

The last needs a promise from the converter:
- Each clip plane adds at most one vertex. There were five; the far plane makes six, and the
  buffers now hold 17.
- So `../extern/lite-godot/tools/convert.py` now refuses any face of more than 11 vertices (`MAX_FACE_VERTS`).
- It no longer merges two faces into one that would be larger.
- The cathedral's largest face has 8 vertices, and its blob is byte-identical.

The walk ROM's stack has 4,812 bytes since the fog: it uses 2,072 in the cathedral, 2,328 in
ww_chasm and 2,292 in ww_2fort. EWRAM has
15 KB to spare. The walk ROM keeps up to 80 KB of textures there, the renderer ROM up to 96 KB.

## Next steps

1. **On a real Micro.** The walk ROM runs the benchmark at boot, then hands the player over.
2. **Outdoor maps draw too slowly.** The far plane with fog (above) takes the 2fort bridge from
   7.5 to 12 fps in the half-rows view. The rest is per-node and per-face work:
   - the PVS marking, which tests every leaf's bit;
   - faces beyond the far plane, transformed only to be rejected;
   - simpler distant geometry.
3. **The renderer's stack.** The BSP walk recurses, and deeper trees go deeper. ww_chasm now
   peaks at 2,524 of the renderer ROM's 4,208 bytes; a loop with its own stack would bound it.
4. **Casting.** A projectile is one trace a tick, and a hitscan one trace. Cheap at these costs;
   what remains is the sprites to show them.
5. **More bodies:** the player walks through a `hop::lite` simulator now, in this ROM too, but alone
   in it. The lite bench puts it among bodies ([PHYSICS.md](PHYSICS.md)); here its creatures
   would need sprites.
   - **Sliding along a wall costs.** lite lets a box moving along a surface creep into it by a
     hair, and the player then slides along the wall a hair inside it. Each trace that starts
     there pays for hop-godot's push-out search before it traces again from outside. On
     ww_2fort that is ticks 188–196: about 8× an ordinary tick, and the worst tick, 424K cycles
     (it was 96K when pmove traced the hulls directly). Keeping the box out of the surface, in
     the level or in lite's along rule, would remove it.
6. **ww_2fort**, as the plan's exit asks: `make walk-bench WALK_MAP=ww_2fort` (with fog from 400
   to 800 units; `WALK_FOG=` for none). Its route should take in the bridge.

## Build and run

```sh
cd gba
make walk-bench   # run in mGBA, run on the PC, then compare the hashes
make walk         # just build/walk.gba
make walk-bench WALK_MAP=ww_chasm WW=/path/to/wizardwars   # a Wizard Wars map
```

It needs what the trace bench needs (see [TRACE.md](TRACE.md)). `WW` defaults to
`../../wizardwars`, a checkout beside this one. The steps:

1. `build/walk.gba` (`build/walk_<map>.gba` for a Wizard Wars map) runs in mGBA. It logs to
   `build/walk_gba.txt` (`walk_<map>_gba.txt`). The half-rows replay's screenshots go to
   `build/walk_shots` (`walk_<map>_shots`).
2. `build/walk_host` runs the ticks on the PC.
3. The run ends with "GBA and PC agree bit for bit".

`WALK_ISA` and `WALK_OPT` choose the code's instruction set and optimisation, as the other benches do.

After the benchmark, the player is yours:

| Input | Walking |
|---|---|
| D-pad up / down | forward / back |
| D-pad left / right | turn |
| L / R | strafe |
| A | jump; swim up |
| B (held) | walk, not run |
| Select + up / down | look up / down |
| Select + L / R | change view: full, status bar, half rows |
| Start | run the benchmark again |

The HUD shows the frame rate, the render and tick times in milliseconds, and the traces in the last
tick.

| Path | What |
|---|---|
| `extern/pmove-godot/src/pmove.h` | the player move, in fixed16, over any world |
| `extern/pmove-godot/src/pmove_world.h` | pmove's world: its traces through a `hop::lite` simulator or full hop's, and the player's body in it, written once against the calls the two share |
| `../extern/lite-godot/src/walk_script.h`, `../native/wanderyn/player_config.h` | the scripted player; Wanderyn's player's speeds |
| `../extern/lite-godot/src/lite_world.h` | the level: hop-godot's `hop::lite` traceables (hulls and ground, and what is water), given this map |
| `../extern/lite-godot/src/walk_player.h` | the player's world and tick, the eye between ticks, the ticks due a frame: shared with the fx-CG50 port |
| `../extern/lite-godot/src/flight.h` | turning and looking in play, shared with the renderer ROM and the fx-CG50 port |
| `src/walk_main.cpp` | the ROM and `walk_host`: the script, the timings, the replay, play |
| `src/screen.h` | keys, page flips and views, shared with the renderer ROM |
| `src/walkdata.S` | the map and the hulls in ROM, for the map the Makefile names |
