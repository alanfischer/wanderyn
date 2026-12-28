# Spike 0b: the BSP hull trace in fixed point

> Notes from the spikes, with the numbers as they were measured. The game ROM
> ([README.md](README.md)) builds on this work; the trace bench (`make trace-bench`) and its
> harness have since been removed for it, and are in the git history before the game ROM.

Spike **0b** from the GBA port plan (`wizardwars/plans/gba_port.md`): run hop-godot's GoldSrc
hull trace in hop's `fixed16` on the ARM7. Every collision with the map goes through it: pmove's
walking, hop's bodies against the world, projectiles and hitscan. hop-godot's version was
`double` throughout, which on the GBA would be software floating point in the hottest path in
the game. It is now templated on the scalar in hop-godot itself (`src/hop_bsp_hull.h`, from
hop-godot PR #95, merged; `extern/hop-godot` is pinned to its merge commit), and the GBA runs
that same file in `fixed16`.

**Exit criterion:** fractions and normals agree with the `double` trace within tolerance, and
the average trace takes about 5K cycles or less on the ARM7.

## Verdict

- **It passes.** The average trace takes **4,574 cycles** (0.27 ms), and a walking player's
  trace takes 3,814. That is from ROM, with nothing in IWRAM but the divide. It is faster than
  the private copy this spike started with (4,730), though sharing the file first cost 48%
  (below).
- **The results match the game's.** Over 4,000 traces, the fixed16 trace and the game's
  `double` one agree on every outcome (hit or not, started in solid or not) and on every plane
  hit. Endpoints differ by 0.0003 map units on average and 0.006 at the 99th percentile. The
  worst is 0.022 units, on a 2,000-unit hitscan. A map unit is an inch.
- **It is the game's code.** The `double` instantiation of hop-godot's templated file gives the
  original file's results bit for bit: every entry point, on 200,000 random inputs, with GCC
  and Clang, with and without FMA. So the differences above are fixed16's alone.
- **The GBA and the PC agree bit for bit.** `make trace-bench` checks this each time.

## Results

ARM code at `-O3`, run from ROM (3/1 wait states). Cycles are per trace, measured by the GBA's
timers in mGBA, on the cathedral's hulls.

| Trace | Count | Mean | Median | p90 | Worst | Endpoint error, p99 | Worst |
|---|---|---|---|---|---|---|---|
| Hull 1 (standing player) | 2,401 | 3,814 | 3,123 | 5,448 | 9,983 | 0.0002 | 0.0005 |
| Hull 3 (crouched) | 170 | 4,064 | 4,312 | 5,927 | 8,396 | 0.0002 | 0.0002 |
| Hull 0, a point (projectiles) | 824 | 6,138 | 6,005 | 10,041 | 24,019 | 0.010 | 0.022 |
| Hull 0, a small box | 605 | 5,602 | 5,757 | 7,930 | 15,281 | 0.0003 | 0.0005 |
| **All** | 4,000 | **4,574** | 4,490 | 6,949 | 24,019 | 0.006 | 0.022 |

The trace set imitates the game's mix, from points spread across the map:

- **Hulls 1 and 3:** from where a player comes to stand, one tick of walking (up to 24 units),
  pmove's 2-unit ground check, its 18-unit step down and step up, and falls of up to 40 units.
- **Hull 0, a point:** projectiles 32 to 128 units long, and hitscans up to 2,048.
- **Hull 0, a small box:** items, gibs and small creatures, 4 to 24 units across, moving up to 40
  units from where they rest. The trace grows the planes by the box as it descends.

The plan asked for traces recorded from a `bot_soak` match. Wanderyn has no bots, so these
are generated instead, by `tools/trace_check`: the standing spots come from dropping random open
points to the floor with hop-godot's own trace.

The worst cases are long hitscans, which cross many planes. Each crossing costs a divide.

### What it costs in a game

Estimated here as 6 to 10 traces a tick for a walking body, and now measured
([WALK.md](WALK.md)): GoldSrc's player move, walking the cathedral, makes **6.5 traces a tick**
on average (median 9, worst 13), and a tick takes 29,930 cycles. That is 3.6% of the CPU at 20
ticks a second for each walking body. The player and three creatures would take about 14%.

## How it works

hop-godot's `src/hop_bsp_hull.h` is the walk out of its `hop_bsp_traceable.h`, templated on the
scalar `S`. The traceable includes it and runs it in `double`. It holds:

- the contents walk;
- Quake's `SV_RecursiveHullCheck`, with hop-godot's additions: the mover's box expanding the
  planes (turned boxes and capsules included), the crosspoint back-off and the exit record;
- the point and box sweeps, the stuck band and the off-surface sweep;
- the push-out search and its nearest-leaf fallback.

Only the `hop::traceable` class stays `double`-only. Where the scalars differ, `hull_math<S>`
says how: plane records, constants, and the two products a normal enters. The `double` side is
the original code, with operands grouped as they were. hop-godot's `test_bsp_hull_fixed` runs
every entry point in `fixed16` against `double`.

`../extern/lite-godot/tools/convert_hulls.py` writes the map's four collision trees in the layout the `fixed16` side
reads, 47 KB for the cathedral:

- **Planes:** `hopbsp::fixed_plane`, distances in Q16.16.
- **Nodes:** `hopbsp::aligned_clipnode`. Hull 0's nodes are stored like clipnodes, with a leaf's
  contents in place of its index, so all four trees are one format. `trace_check` checks the
  rewrite: the blob's trees with the BSP's own planes, in `double`, give the BSP's results bit
  for bit.

**Normals are Q2.30, not Q16.16.** A plane's distance `n·p` is summed at 64 bits either way,
with `smull` on the ARM, so the finer normal costs nothing. With Q16.16 normals each component
is off by up to 2⁻¹⁷, which moves a sloped plane by about 0.01 units 1,500 units from the
origin. That is enough to put a start that is just outside `DIST_EPSILON` (1/32) just inside it.
Starts like that are common, since every trace begins where the last one stopped. With Q16.16
normals the worst endpoint error was 0.63 units, and hull 3's p99 was 0.44. With Q2.30 they are
0.022 and 0.0002.

### What got it here

| Step | Mean |
|---|---|
| ARM code, `-O2`, the trace's inputs copied into fixed16 arrays | 5,648 |
| The inputs read in place (GCC had turned the copies into `memcpy`) | 5,151 |
| `-O3` | 4,730 |
| The same walk from hop-godot's shared, templated file, as first written | 6,989 |
| Trees read through aligned records: hop_bsp's are packed, so the ARM7 read them a byte at a time | 5,626 |
| A sweep points at the mover's basis instead of copying it (it was a 92-byte `memset` per trace) | 5,397 |
| The tree's format (nodes or clipnodes) decided once per walk, not at every node | 5,044 |
| Point or box decided once per walk too, and no divide where the crosspoint is the start | 4,894 |
| The result zeroed a field at a time: as zero-initialisers GCC made them a `memset` call | **4,574** |

Both scalars share these changes, and the `double` results did not move.

Tried and not kept:

| Change | Mean | Effect |
|---|---|---|
| Thumb, `-O2` | 7,026 | +49% |
| Thumb, `-O3` | 11,600 | +145% |
| `-Os` | 7,043 | +49% |
| The walk in IWRAM (2.3 KB), on the private copy | 4,075 | −14% |

As for hop, IWRAM helps but is the renderer's to spend. GCC ignores a section attribute on a
template's instantiation, so the IWRAM build moved the walk's section with `objcopy` after
compiling.

## Next steps

1. ~~Count pmove's traces~~: done, in [WALK.md](WALK.md).
2. ~~Connect it to hop~~: done. hop-godot's lite traceables (wired up in `../extern/lite-godot/src/lite_world.h`) make
   these hulls and the island's ground one `hop::lite::traceable`, and pmove's movement through it is checked against the walk's. See
   [PHYSICS.md](PHYSICS.md).

## Build and run

```sh
cd gba
make trace-bench   # check on the PC, run in mGBA, then compare the hashes
```

It uses wanderyn's `extern/hop-godot` (`git submodule update --init extern/hop-godot`), or a
hop-godot checkout named by `HOP_GODOT=` that has `src/hop_bsp_hull.h`.
The steps:

1. `build/trace_check` runs on the PC. It writes the trace set `build/cathedral_traces.bin`, and
   prints the double and fixed16 comparisons above to `build/trace_check.txt`.
2. `build/trace.gba` runs in mGBA and logs its timings to `build/trace_gba.txt`.
3. The run ends with "GBA and PC agree bit for bit".

`TRACE_ISA`, `TRACE_OPT` and `TRACE_EXTRA` work as `PHYS_ISA`, `PHYS_OPT` and `PHYS_EXTRA` do for
the physics bench.

| Path | What |
|---|---|
| hop-godot's `src/hop_bsp_hull.h` | the hull trace, templated on the scalar |
| `../extern/lite-godot/src/hull_blob.h` | reads the hull blob and the trace set |
| `src/trace_bench.cpp` | the bench, for the GBA and the PC |
| `src/tracedata.s` | the hulls and the trace set in ROM |
| `../extern/lite-godot/tools/convert_hulls.py` | BSP to the hull blob |
| `tools/trace_check.cpp` | writes the trace set, checks the blob's trees and measures fixed16 against double |
