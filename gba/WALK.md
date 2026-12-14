# Walking the cathedral: renderer, trace and player move in one frame

This is the first step of the GBA port plan's Phase 2 (`wizardwars/plans/gba_port.md`), whose exit is "one
player runs, jumps and casts around ww_2fort on a real Micro". It puts the three spikes into one ROM, in
Wanderyn's cathedral:
- the renderer (0a, [README.md](README.md));
- the hull trace in fixed16 (0b, [TRACE.md](TRACE.md));
- a player moved through that trace by GoldSrc's player move, ported to fixed16 (`src/pmove.h`).

The D-pad drives the player, and the frame draws what they see.

It answers two questions. **Do the budgets add up** when the walk and the drawing share the frame?
And **how many traces does a walking player really make** in a tick?

## Verdict

- **The walk is cheap.** A tick takes **28,162 cycles** on average (1.7 ms). That is **3.4% of the CPU**
  at 20 ticks a second. The worst tick takes 87,384 cycles (5.2 ms).
- **It makes 6.5 traces a tick on average**:
  - The median is 9 and the worst is 13. Ticks in the air make fewer traces than ticks walking into
    walls.
  - TRACE.md estimated 6 to 10.
  - A trace costs 4,321 cycles on average, inside 0b's 4,574.
  - So a tick is about **all trace**: 6.5 × 4,321 is 28,087 of its 28,162 cycles.
- **The frame stays the renderer's.** Played in real time, the walk takes 22K to 35K cycles of each frame.
  The drawing takes 505K to 902K, on average for each view. With the walk running:

  | View | Pixels drawn | Mean fps | Median | 90% of frames at least | Frames at 15+ fps |
  |---|---|---|---|---|---|
  | Full screen | 120 × 160 | 15.7 | 14.9 | 11.9 | 75% |
  | Status bar of 32 rows | 120 × 128 | 18.2 | 19.9 | 14.9 | 93% |
  | Half the rows, each shown twice | 120 × 80 | 25.2 | 29.9 | 19.9 | **100%** |

  Every frame of the half-rows view is at 15 fps or more. No tick was dropped in any view: the
  ticks keep to 20 Hz whatever the frame rate.
- **The GBA and the PC agree bit for bit** over 1,200 ticks. `make walk-bench` checks this each
  time.

What it leaves for the rest of a game, in the half-rows view at 15 fps:
- A frame has 1,123,584 cycles: four vertical blanks.
- The drawing takes 505K of them on average, and even the slowest frames on the route fit.
- Each further walking body would cost about 3.4% of the CPU, as the player does. So the player
  and three creatures, walking, would take about 14%.

## How it was measured

The ROM runs one scripted minute of play twice.

**First, timed back to back:** 1,200 ticks, each timed with the GBA's timers, with the traces it
made. It hashes the player after every tick. `walk_host` runs the same ticks on the PC and must give
the same hash.

**Then in real time, once per view:** 600 ticks are run at 20 Hz on the GBA's clock. A frame is drawn
between ticks as fast as it goes, with the camera placed between the last two ticks' positions.
Frames are timed flip to flip, so they include the wait for the vertical blank.

The script is a wanderer. It starts at the map's player start. It walks and sprints, turns when
something stops it, and now and then strafes or jumps. It reads only the player's own state, so the
same ticks come out however the frames fall. Over the minute it covers about 800 × 1,000 units of
the floor, and jumps.

These are mGBA's cycle counts, with cart wait states as carts run them (3/1, prefetch on). The code
is ARM at -O3 from ROM, as in spike 0b. Only the divide and the renderer's hot loops are in IWRAM.

## The player move

`src/pmove.h` is GoldSrc's `PM_PlayerMove` (pm_shared.c) for a player walking and in the air. It is
in hop's `fixed16` over hop-godot's hull trace. The game's pmove-godot descends from the same code.
The pieces:
- the ground check;
- friction;
- ground and air acceleration;
- `PM_FlyMove`'s slide, along up to four planes, along the crease of two, or stopping in a corner;
- `PM_WalkMove`'s step up, kept when it gets further than the plain slide;
- pmove-godot's step down, which keeps a player on stairs and ramps on the ground.

The speeds are Wanderyn's player's (`scripts/player.gd`), at 40 map units to the metre:
- walk at 200 units a second and sprint at 400;
- jump at 240;
- gravity of 588.

Left out for now: ducking, water, ladders, movers and edge friction.

**The player is GoldSrc's hull 1**, the standing player: a 32 × 32 × 72 box, with the eye 64
above the floor. The game's player is a capsule 44 units across and 100 tall, moved by Godot. The map's
compiled hulls are GoldSrc's boxes, so matching the game's size means compiling a hull for it, or
deciding the GBA's player is hull 1.

**Fixed16 and velocities.** Q16.16 holds up to 32,767. So the product of two velocities overflows past
181 units a second, a walk's pace. `fly_move` compares the slid velocity with the one it started
with, and did this in fixed16. When it overflowed, the slide stopped dead after its first plane,
and the player stuck to walls. That comparison is now a 64-bit dot product. The others are safe:
- every other dot product has a unit normal or direction on one side;
- the friction's speed is hop's exact 64-bit length;
- the step comparison squares one tick's travel, which the velocity cap keeps under 100 units an axis.

## Fitting it in IWRAM

The renderer had already filled IWRAM. The walk ROM adds the trace, the player move and the walk's
own state, and it fits with 268 bytes to spare. Making room took:

| Change | Freed (bytes) |
|---|---|
| Formatting the log with the HUD's own number routines, not `snprintf` (newlib's locale tables are IWRAM data) | 2,088 |
| Each routine in `fixed16_gba.s` in its own section, so the linker drops the ones a ROM doesn't call (the walk needs only the divide) | 388 |
| The hull headers (`hulls_`) in EWRAM: they are read once a trace | 112 |
| The renderer's clip buffers for 16 vertices, not 32 | 320 |

The last needs a promise from the converter:
- Each of the five clip planes adds at most one vertex.
- So `tools/convert.py` now refuses any face of more than 11 vertices (`MAX_FACE_VERTS`).
- It no longer merges two faces into one that would be larger.
- The cathedral's largest face has 8 vertices, and its blob is byte-identical.

The stack uses 2,608 of the 4,364 bytes left to it.

The renderer's own benchmark is unchanged: the same pixels, and the same positions pass. The trace
and physics benches give the same hashes and times as before.

## Next steps

1. **On a real Micro.** The walk ROM runs the benchmark at boot, then hands the player over.
2. **Decide the player's hull:** hull 1, or a hull compiled to the game's size.
3. **Casting.** A projectile is one trace a tick, and a hitscan one trace. Cheap at these costs;
   what remains is the sprites to show them.
4. **More bodies:** creatures through the same player move, against the 20% budget.
5. **ww_2fort**, as the plan's exit asks.

## Build and run

```sh
cd gba
make walk-bench HOP=/path/to/hop   # run in mGBA, run on the PC, then compare the hashes
make walk HOP=/path/to/hop         # just build/walk.gba
```

It needs what the trace bench needs (see [TRACE.md](TRACE.md)). The steps:

1. `build/walk.gba` runs in mGBA. It logs to `build/walk_gba.txt`, and the half-rows replay's
   screenshots go to `build/walk_shots`.
2. `build/walk_host` runs the ticks on the PC.
3. The run ends with "GBA and PC agree bit for bit".

`WALK_ISA` and `WALK_OPT` choose the code's instruction set and optimisation, as the other benches do.

After the benchmark, the player is yours:

| Input | Walking |
|---|---|
| D-pad up / down | forward / back |
| D-pad left / right | turn |
| L / R | strafe |
| A | jump |
| B (held) | walk, not run |
| Select + up / down | look up / down |
| Select + L / R | change view: full, status bar, half rows |
| Start | run the benchmark again |

The HUD shows the frame rate, the render and tick times in milliseconds, and the traces in the last
tick.

| Path | What |
|---|---|
| `src/pmove.h` | the player move, in fixed16 |
| `src/walk_main.cpp` | the ROM and `walk_host`: the script, the timings, the replay, play |
| `src/screen.h` | keys, page flips and views, shared with the renderer ROM |
| `src/walkdata.s` | the map and the hulls in ROM |
