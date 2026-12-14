# Spike 0b: the BSP hull trace in fixed point

Spike **0b** from the GBA port plan (`wizardwars/plans/gba_port.md`): run hop-godot's GoldSrc
hull trace in hop's `fixed16` on the ARM7. Every collision with the map goes through it: pmove's
walking, hop's bodies against the world, projectiles and hitscan. hop-godot's version
(`hop_bsp_traceable.h`) is `double` throughout, which on the GBA would be software floating
point in the hottest path in the game.

**Exit criterion:** fractions and normals agree with the `double` trace within tolerance, and
the average trace takes about 5K cycles or less on the ARM7.

## Verdict

- **It passes.** The average trace takes **4,730 cycles** (0.28 ms), and a walking player's
  trace takes 4,007. That is from ROM, with nothing in IWRAM but the divide.
- **The results match hop-godot's.** Over 4,000 traces, the fixed16 port and hop-godot's
  `double` trace agree on every outcome (hit or not, started in solid or not) and on every
  plane hit. Endpoints differ by 0.0003 map units on average and 0.006 at the 99th percentile.
  The worst is 0.022 units, on a 2,000-unit hitscan. A map unit is an inch.
- **The port is faithful.** The same template built with `double` gives hop-godot's results bit
  for bit on all 4,000 traces. So the differences above are fixed16's, not the port's.
- **The GBA and the PC agree bit for bit.** `make trace-bench` checks this each time.

## Results

ARM code at `-O3`, run from ROM (3/1 wait states). Cycles are per trace, measured by the GBA's
timers in mGBA, on the cathedral's hulls.

| Trace | Count | Mean | Median | p90 | Worst | Endpoint error, p99 | Worst |
|---|---|---|---|---|---|---|---|
| Hull 1 (standing player) | 2,401 | 4,007 | 3,266 | 5,770 | 10,580 | 0.0002 | 0.0005 |
| Hull 3 (crouched) | 170 | 4,250 | 4,378 | 6,136 | 8,719 | 0.0002 | 0.0002 |
| Hull 0, a point (projectiles) | 824 | 6,473 | 6,262 | 10,650 | 25,794 | 0.010 | 0.022 |
| Hull 0, a small box | 605 | 5,362 | 5,683 | 7,550 | 15,077 | 0.0003 | 0.0005 |
| **All** | 4,000 | **4,730** | 4,693 | 7,090 | 25,794 | 0.006 | 0.022 |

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

An estimate, not yet measured: pmove makes something like 6 to 10 traces a tick for a walking
body (the ground check, up to four slide moves, the step up and down). At 4,000 cycles each and
20 ticks a second, that is 3 to 5% of the CPU for each walking body. The player and three
creatures would take 12 to 20%. Counting pmove's traces is one of the next steps.

## How it works

`src/hull_trace.h` is the core of hop-godot's `hop_bsp_traceable.h`, templated on the scalar.
Its parts are:

- the contents walk;
- Quake's `SV_RecursiveHullCheck`, with hop-godot's additions: the mover's box expanding the
  planes, the crosspoint back-off and the exit record;
- the point and box sweeps.

It is ported line for line, with `double` replaced by `S`. Left out are:

- turned movers, since the GBA keeps rotation off;
- the push-out, the stuck band and the nearest-leaf fallback;
- the `hop::traceable` class around it all.

`tools/convert_hulls.py` writes the map's four collision trees, 47 KB for the cathedral:

- **Planes:** distances in Q16.16.
- **Nodes:** hull 0's nodes are stored like clipnodes, with a leaf's contents in place of its
  index, so one walk serves all four trees.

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
| `-O3` | **4,730** |

Tried and not kept:

| Change | Mean | Effect |
|---|---|---|
| Thumb, `-O2` | 7,026 | +49% |
| Thumb, `-O3` | 11,600 | +145% |
| `-Os` | 7,043 | +49% |
| The walk in IWRAM (2.3 KB) | 4,075 | −14% |

As for hop, IWRAM helps but is the renderer's to spend. GCC ignores a section attribute on a
template's instantiation, so the IWRAM build moved the walk's section with `objcopy` after
compiling.

## Next steps

1. **Template the file in hop-godot itself**, so the game and the GBA share one trace, as the plan
   says. This port is the core of it, and it checks out against the original. The remainder is
   the push-out and stuck band, which are the same kind of change, and the `hop::traceable`
   class.
2. **Count pmove's traces** per tick for a walking body, to turn the estimate above into a
   number.
3. **Connect it to hop** on the GBA: a fixed16 `hop::traceable` over these hulls, so the bodies
   of spike 0c collide with the map, and a test that pmove's movement through it matches.
4. **The island:** its terrain is a heightmap, not BSP, so it needs a second traceable.

## Build and run

```sh
cd gba
make trace-bench HOP=/path/to/hop   # check on the PC, run in mGBA, then compare the hashes
```

It needs wanderyn's `extern/hop-godot` checked out, or `HOP_GODOT=` set to a hop-godot checkout.
The steps:

1. `build/trace_check` runs on the PC. It writes the trace set `build/cathedral_traces.bin`, and
   prints the double and fixed16 comparisons above to `build/trace_check.txt`.
2. `build/trace.gba` runs in mGBA and logs its timings to `build/trace_gba.txt`.
3. The run ends with "GBA and PC agree bit for bit".

`TRACE_ISA`, `TRACE_OPT` and `TRACE_EXTRA` work as `PHYS_ISA`, `PHYS_OPT` and `PHYS_EXTRA` do for
the physics bench.

| Path | What |
|---|---|
| `src/hull_trace.h` | the hull trace, templated on the scalar |
| `src/hull_blob.h` | reads the hull blob and the trace set |
| `src/trace_bench.cpp` | the bench, for the GBA and the PC |
| `src/tracedata.s` | the hulls and the trace set in ROM |
| `tools/convert_hulls.py` | BSP to the hull blob |
| `tools/trace_check.cpp` | writes the trace set and checks the port against hop-godot |
