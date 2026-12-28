# Spike 0c: hop on the ARM7

> Notes from the spikes, with the numbers as they were measured. The game ROM
> ([README.md](README.md)) builds on this work; the physics, heightfield and lite benches (`make
> physics-bench`, `hf-bench`, `lite-bench`) and its harness have since been removed for it, and
> are in the git history before the game ROM.

Spike **0c** from the GBA port plan (`wizardwars/plans/gba_port.md`): run
[hop](https://github.com/alanfischer/hop)'s `demo_bounce` scene, with rotation off, on the GBA.
The question is whether the physics fits beside the renderer.

**Exit criterion:** a 20 Hz tick with 8 bodies takes 20% of the frame or less. That is 167,772
cycles of the 838,861 in a 50 ms tick at 16.78 MHz.

## Verdict

- **The full simulator now meets 20 Hz on the mean.** A mean tick takes 101k cycles, which is
  12% of the CPU, and p90 is 148k (18%). It started at 264k (32%). Most of the changes are in
  hop itself, merged into hop's `main` (`2ab2b9b`); see [What got it here](#what-got-it-here).
- **The worst ticks still miss.** The worst at 20 Hz is 500k cycles (30 ms). The worst one
  studied was one GJK query that never converged; see [The worst tick](#the-worst-tick).
- **`hop::lite` passes easily.** It is hop's translation-only simulator and needs no heap. It runs
  the same room in 31k cycles a tick (4%) at 20 Hz. However, lite only knows static boxes, so
  colliding with the world needs spike 0b's BSP hull trace.
- **Memory is the other cost.** The full simulator uses 77 KB of heap and a 9 KB stack. The
  renderer already uses 211 KB of EWRAM and a 4.4 KB IWRAM stack.

Every run below gives bit-for-bit the same final state on the GBA (in mGBA) and on a PC.
`make physics-bench` checks this each time. The ARM divide and root give hop's own results,
so `PHYS_FAST_DIV=0` and `PHYS_FAST_SQRT=0` end the same way.

## Results

ARM code at `-O3`, run from ROM (3/1 wait states), with hop's fixed16 divide replaced by an ARM
routine in IWRAM. Cycles are per tick, measured by the GBA's timers in mGBA.

| Run | Scene | Tick | Mean | Median | p90 | Worst | CPU |
|---|---|---|---|---|---|---|---|
| translate_50ms | bounce, no rotation | 50 ms | 101k | 76k | 148k | 500k | **12%** |
| translate_66ms | bounce, no rotation | 66 ms | 118k | 101k | 188k | 406k | 11% |
| translate_100ms | bounce, no rotation | 100 ms | 144k | 132k | 231k | 466k | 9% |
| translate_16ms | bounce, no rotation | 16 ms | 88k | 76k | 133k | 263k | 32% |
| rotate_50ms | bounce, with rotation | 50 ms | 364k | 300k | 556k | 1,908k | 43% |
| grenades_50ms | 8 small spheres | 50 ms | 61k | 10k | 174k | 316k | 7% |
| translate_50ms_cheap | bounce, cheap settings | 50 ms | 87k | 80k | 128k | 208k | 10% |
| grenades_50ms_cheap | 8 small spheres, cheap | 50 ms | 55k | 53k | 126k | 183k | 7% |
| lite_bounce_50ms | bounce in `hop::lite` | 50 ms | 28k | 26k | 39k | 70k | **3%** |
| lite_bounce_100ms | bounce in `hop::lite` | 100 ms | 40k | 37k | 59k | 76k | 2% |

What the scenes are:

- **bounce** is `scenes::build_bounce` from hop's examples: a closed 6 m room and 7 moving bodies
  (a box, two capsules, an octahedron and three spheres) with 4 springs and ropes. The plan's
  "8 bodies" is about the same load. "No rotation" sets each body's inertia to zero.
- **grenades** is closer to a game's load. Eight 10 cm spheres are thrown at 6 m/s in the same
  room and bounce until they rest. Ticks in flight and settling cost up to the p90; once all
  are asleep a tick costs 10k. So the mean hides the peaks.
- **cheap** runs the full simulator with cheaper settings: Euler rather than Heun, 4 solver
  iterations rather than 16, plane inflation rather than GJK, and no angular integration. These
  mostly trim the worst ticks.
- **lite** is `examples/c64/bounce_scene.h`, the same room built for `hop::lite`, run here with
  fixed16.

For comparison, at 16 ms ticks the GBA's median is 76k cycles (4.5 ms). On the Amiga
port, the 68020 at 14 MHz takes 0.24M cycles for the same tick.

## What got it here

The mean cycles per tick of translate_50ms after each step. The first four are the port; the
rest are changes to hop (in its `main` since `2ab2b9b`) and to the divide and the root.

| Step | Mean | CPU |
|---|---|---|
| Thumb from ROM, with GCC's 64-bit multiply and divide | 609k | 73% |
| ARM code (`smull`), `-O2` | 453k | 54% |
| Plus an IWRAM ARM divide via `HOP_FIXED16_DIV_RAW` | 276k | 33% |
| `-O3` | 264k | 32% |
| The contact solver stops once a sweep changes nothing | 250k | 30% |
| fixed16 `sqrt`: the first Newton step is a shift | 241k | 29% |
| A reciprocal divide in place of the restoring one | 230k | 27% |
| Fast paths for no spin, no drag and no damping; Heun's constants kept | 227k | 27% |
| The broadphase reach bounds the length rather than taking a `sqrt` | 214k | 26% |
| Static bodies are no longer woken by impacts | 134k | 16% |
| Static bodies go to sleep at once | 109k | 13% |
| hop's fixed16 `sqrt` made exact: a fourth Newton step and a check | 113k | 13% |
| An ARM square root through `HOP_FIXED16_SQRT_RAW` | **101k** | **12%** |

In the Thumb build, `__muldi3` took 25% of the time and `__udivmoddi4` took 24%. Thumb-1 has no
long multiply, and the ARM7 has no divide instruction.

**The statics were the largest cost.** The room's six walls are infinite-mass bodies. Every
impact woke the wall it hit, and a woken wall ran `update_solid` every tick: integrating, a
broadphase query, and a trace of a zero-length move against each wall it touches. That was
five of the eleven body updates a tick, and most of the box-box tests. A static body now isn't
woken by an impact and goes to sleep as soon as it is checked. Moving one with `set_position`
still wakes it. This is the one change to hop's behaviour; every bench run still ends in the
same state.

**The solver's early exit** is exact. Gauss–Seidel stops when a whole sweep, friction included,
applied no impulse, since every later sweep would do the same. It helps most once bodies rest:
grenades went from 161k to 127k at that step.

**The divide**, `gba_div16` in `../extern/lite-godot/gba/fixed16_gba.s`, takes about 110 cycles, down from 180. It
normalises the divisor, looks up a 9-bit reciprocal in a 512-byte table, refines it with two
Newton steps, multiplies, and fixes the quotient up from the remainder. It gives hop's exact
result (`a·2¹⁶/b` truncated, saturating on zero). A model of it was checked on every normalised
divisor and 400M random pairs, and the ROM checks it at boot against hop's formula on 20,324
pairs: random ones, the largest quotients, and divisors near powers of two. Quotients that
overflow 32 bits take a slow path in C.

The other hop changes are also exact: each skips work whose result is known (a rotation by an
identity, a zero spin, a zero drag) or replaces a value only used as a bound. The broadphase
reach was `|v|`; it is now `(|x| + |y| + |z| + max) / 2`, which is never smaller and at most
1.225 times larger.

Tried and not kept:

| Change | Mean | Effect |
|---|---|---|
| `-Os` | 404k | +53% |
| Thumb at `-O3`, with ARM multiply, divide and fused hooks in IWRAM | 319k | +21% |
| hop's stack in EWRAM, to free IWRAM | 313k | +18% |
| Faster ROM wait states (2/1) | 260k | −1.5% |
| One wait state for EWRAM (the Micro can't) | | −1.7% |
| The hottest 16 KB of hop's code in IWRAM | 228k | −14% |
| GCC scheduling flags | | none |

Measured against 264k. Code in IWRAM helps, but IWRAM is what the renderer needs most.

Config settings, measured with `PHYS_TRY` (the scene is chaotic, so small changes are noise):

- `accurate_narrowphase = false` (plane inflation rather than GJK) is about 10% faster and
  removes the worst ticks; see below.
- Euler integration is slower: it takes more contacts.
- 4 solver iterations rather than 16 is mixed, since the early exit already ends most ticks
  sooner.

### The square root

hop's fixed16 `sqrt` was three Newton steps, which landed above the exact root
`floor(sqrt(raw · 2¹⁶))` for 62% of inputs, by up to 2e-4 of the root. It is now exact, as
fixed8's and fixed12's are: a fourth step leaves the root or one over, which a multiply
settles. That takes three divides, about 580 cycles here, and moved the bodies' paths, so
the numbers from this step on are a new set: the table's 109k to 113k is both.

`gba_sqrt16`, in `../extern/lite-godot/gba/fixed16_gba.s`, is the same exact root digit by digit, with no divide: the
top 16 bits by Wilco Dijkstra's three instructions a bit, then 4 a bit for the last 8. It
takes 129 cycles a call, through hop's new `HOP_FIXED16_SQRT_RAW` hook (fixed8 and fixed12 have
the same hook). A tick of translate_50ms takes 20 roots, and the ARM root takes it from 113k
to 101k with the same final states: 11%. rotate_50ms takes 79 roots a tick and goes from 415k
to 364k.

The C version in `src/fixed16_sqrt.h` was checked against the exact root on every positive
raw, and hop's new root on every raw. The ROM checks `gba_sqrt16` against the C version at boot
on 20,157 raws (1,000,157 with no differences, once).

### The worst tick

Before the exact root, the worst tick of translate_50ms (tick 65, 619k cycles) was one GJK
distance query, during conservative advancement against the octahedron, that ran all 32 iterations without
converging. Each iteration costs about 11k cycles in fixed16. This looks like a convergence
problem in hop's GJK with fixed16 precision, and it should be fixed there. Until then the plane
inflation narrowphase avoids it: translate_50ms_cheap's worst tick is 217k.

## Memory

- **Heap: 77 KB** at peak, for the bounce scene, from `make_shared` bodies, shapes and hop's
  vectors. It was 85 KB before the statics slept. The peak follows the bodies' paths: it was
  73 KB with the inexact root. The renderer already uses 211 KB of EWRAM's 256 KB, so the two
  don't fit together as they are.
- **Stack: 8.9 KB.** The renderer's IWRAM stack is 4.4 KB, and running hop on an EWRAM stack
  costs 18%.
- `hop::lite` needs no heap. Its simulator is a fixed-size struct of a few KB.

## Hop versions

The bench needs a current hop checkout. It uses:

- `examples/scenes.h`;
- the `HOP_FIXED16_*_RAW` and `HOP_FIXED16_FUSED` hooks, `HOP_FIXED16_SQRT_RAW` among them;
- `HOP_THREAD_LOCAL`, for a bare-metal build.

The numbers above are with hop's `main` at `2ab2b9b`, which has the changes described here.
An older hop without `HOP_FIXED16_SQRT_RAW` needs `PHYS_FAST_SQRT=0`. The builds take the hop
pinned under `extern/hop-godot/extern/hop` (`git submodule update --init --recursive
extern/hop-godot`), which has all three; `HOP=` names another checkout.

## hop's heightfield on the ARM7

The game collides with the island's terrain through hop's `heightfield_traceable`
(`hop/traceables/heightfield_traceable.h`): a player's capsule, a solid in hop, swept against
each cell's two triangles. `src/hf_bench.cpp` (`make hf-bench`) times that on the GBA:
- **The setup.** A 64 × 64 crop of the island's ground (32-unit cells) is a heightfield on a
  static solid in `hop::simulator<fixed16>`, in metres with Y up, as the game has it.
- **The moves.** 400 moves like a walking player's. Each box first rests on the ground; then
  it steps up to 20 units and drops 0 to 10, or makes the ground check's 2-unit drop.
- **The comparison.** Each move goes through `simulator::trace_solid`, the query the game's
  `test_motion` makes, and through `../extern/lite-godot/src/ground_trace.h`'s point sweep, the walk's.

| Sweep | Mean | Median | p90 | Worst |
|---|---|---|---|---|
| hop, the game's capsule (0.4 m radius, 1.8 m tall) | 247,520 | 228,663 | 359,252 | 1,007,947 |
| hop, a 32 × 72 × 32 box | 417,283 | 395,080 | 655,295 | 973,612 |
| `ground_trace::sweep`, a point at the feet (before) | 5,663 to 6,779 | | | 12,937 |
| `ground_trace::sweep`, the box over hull 1's grid | 6,538 | 6,603 | 7,496 | 10,604 |

Cycles per sweep, ARM at `-O3` from ROM, with the ARM divide and root.

**Too slow for walking, by about 40 times.** A walking tick makes about 5 traces. At 248K cycles
each that is 1.2M cycles a tick, against the whole 838K of a 20 Hz tick. PC samples put the time
in the per-triangle sweep:
- `hop::project` takes 40%;
- `closest_segment_triangle` and `closest_point_triangle` take 28%;
- the divide takes 7%.

All of it is under `conservative_advance`, which walks a capsule toward each triangle a
closest-distance query at a time. The box goes through GJK instead, and costs more. 0c's
cheaper settings (plane inflation, fewer iterations) don't reach the triangle sweeps.

**Memory.** The run peaks at 53 KB of heap for the 64 × 64 crop, and an 8.9 KB stack:
- `build()` copies every height into a `std::vector`, 4 bytes a point, plus a byte of edge
  flags a cell. The island's 512 × 512 grid would need 1.3 MB of EWRAM, which has 256 KB.
- The walk ROM has 11.6 KB of EWRAM free and a 4 KB stack.

hop's code for this is 168 KB of ROM, which is no constraint.

The GBA and the PC agree bit for bit. hop's capsule and the point agreed on hit or miss in 75% of moves, and the box
and the point in 56%: hop's shape touched slopes the point at the feet cleared. So `ground_trace`
now sweeps the box, as hop-godot traces terrain on the PC: its centre over the floor grown by its
footprint (ISLAND.md). hop's box and it agree in 399 of 400 moves, at the same cost the point had.

## hop::lite in the level

The path the game takes on the GBA: `hop::lite` for the bodies, the player and the creatures
among them, so they meet each other; and the level as one `hop::lite::traceable`, so they meet
the walls and the ground through the same simulator. `traceable` is new in hop (branch
`claude/tender-planck-5548a0`): hop's `traceable` cut to what lite has, with `get_bound`,
`trace_segment` and `trace_solid`. A simulator gets one with `HasTraceable = true`; without it the
simulator is the same code as before. A static body may be given a velocity: lite still never
moves it, but a bounce off it sees it, and a body can't follow it in. That is a body the game
moves itself, such as the player.
The traceable is a static body in the simulator's last slot, `traceable_hit`: a hit on it is
reported with that index, and its bounce is set as any body's,
`set_restitution(traceable_hit, e)`.

The level is hop-godot's (in `extern/hop-godot`): `src/hop_bsp_lite_traceable.h` makes the
BSP's hulls a lite traceable, `src/hop_heightfield_lite_traceable.h` the ground, and
`src/hop_lite_level.h` the two as one. They moved there from here so Wizard Wars can have them.
`../extern/lite-godot/src/lite_world.h` is only Wanderyn's wiring: the map's hulls, its ground's grids for each hull
(`ground_trace::field_of`) and its water level, and the bound. What the level does:
- **Units.** The simulator works in metres, y up, as the game does. In map units lite's rounded-edge
  solve overflows fixed16: it squares a body's offset times its move, about 10⁶ for a body
  moving 20 units a tick. Metres to map units is a multiply by 40, exact.
- **The BSP.** A mover is its box, and the hull is GoldSrc's pick by size, as hop-godot's
  `trace_solid` picks it: under 32 units wide, hull 0 expanded by the box; else hull 1, 2 or 3.
  A creature (24 units wide) is hull 0; a player's box is hull 1. The box is rounded to 1/256
  unit first. Read from metres, a box is a hair off its units: 0.4 m is 15.9998. Until this was
  fixed, the player's box and the crates measured 31.9995 across and took hull 0.
- **The ground.** `ground_trace::sweep`, the walk's, with the box's depth below its centre, on
  the grid the BSP's hull pick names: a sized hull's centre over the floor grown by its
  footprint, hull 0's the point under its middle.
  Both are traced, and the earlier hit is reported; at a tie, the one the move goes into harder.

What it does that a plain hull trace doesn't, each found by a body that misbehaved:
1. **Sunk in.** Hull 0's box sweep says a box touches a surface, not how far it is in. A box
   that starts half into a pillar reads as resting on it. `box_depth` measures it, a point trace
   from the centre against the box's reach, and lite pushes the body out.
2. **Touching and moving along.** The hull walk stops at time 0 on a surface the box touches,
   and says nothing of what is beyond. lite rightly lets the body move along it, and a creature
   sliding along a wall went through the floor. The level traces again from just off the
   surface (twice, for a floor and a wall), then, if still touching, from the centre alone.
3. **The crease.** A box in the crease of a rock and the ground touches both at time 0. Always
   reporting the rock left the ground's part of the velocity on, and the box hung there
   gathering gravity.
4. **Standing on the ground.** The player, walking through lite, went through the fort's walls.
   Its feet were a hair above the ground, and the ground's sweep stops at its last clear sample.
   Rounding in the height alone makes flat ground rise by a hair, so a move along the ground
   met it at time 0. That touch came before the wall, so the level reported it. lite then
   dropped it, as a move along a surface, and the wall went with it. Now, when the feet are within
   1/64 unit of the ground (or under it) and the move goes along it or off it, the ground is
   swept from feet raised to 1/64 unit above it. It stops the move only where it truly rises
   ahead.
5. **Sunk a hair and moving along.** On ww_2fort the player, sliding along a wall, ended 0.001
   unit into it, and the next trace started inside the hull. The level reported only the way out
   of the wall; the move (down, to find the floor) ran along it, so lite dropped it, and the floor
   under the player went with it: the player sank through the floor. Now a box that starts inside
   and moves along or off its way out is traced again from past it, as in 2. If that meets
   nothing, the way out is reported, and lite pushes a body out along it as before.

A fifth was in lite, and is fixed there: on a surface not along an axis, the sweep and the
bounce could round "leaving" differently, and each left the body to the other. A body now
leaves the traceable when its velocity closes slower than a thousandth of the micro collision
threshold (`test_lite`'s slanted wall).

### The player in the world

pmove-godot's `src/pmove_world.h` (in `extern/pmove-godot`) puts the player into the lite simulator,
and is the only world pmove has. pmove (`src/pmove.h` there) moves the player; every trace it makes goes through the lite simulator, so the player
meets creatures and crates as well as the level. And the player is a body in the simulator, so they
meet it. The walk ROM runs this way too, with the player's body the simulator's only one.
- **pmove knows nothing of the level.** `pmove::tick` is templated on its world: `trace` for the
  player's box, `probe` for a point, and `liquid_at`, all in map units. pmove includes neither the
  BSP's hull nor the ground, and nor does `pmove_world`: only the level does. Both moved to
  pmove-godot so Wizard Wars can have them; `../native/wanderyn/player_config.h` sets Wanderyn's speeds.
- **A static body that moves.** The player's body is static, so lite never moves it and nothing
  pushes it, as monsters can't push a player in GoldSrc. After each tick, `place` puts it where
  pmove left the player, with its velocity, and a bounce off the player sees how fast it moves.
  A static body's velocity is new in lite (above).
- **Traces.** Each trace converts its start and move to metres, and its end back. Against the
  level, the player gets what the level's traceable gives: hull 1, and the ground under its feet.
  Against a body, it gets the exact first contact, backed off by DIST_EPSILON as a hull trace
  backs off a plane.
- **Starting in contact.** lite doesn't block a move that starts touching something and goes off
  it or along it, and one that starts sunk in and goes further in stops at once, its normal the
  way out. So there is no GoldSrc `allsolid`, which stops the player dead: pmove has dropped it.
- **Probes and water.** The water jump's look for a bank is a point traced through the lite
  world (`trace_segment`), so a body can be a bank. What counts as water is the level's
  (`lite_world::level::liquid_at`): the BSP's contents, and the ground's water level.

**Does it match?** Until the direct path was removed, the bench ran the walk's scripted minute
(`../extern/lite-godot/src/walk_script.h`) through pmove's own world, which traced the hulls and the ground directly,
and through lite. Each tick ran twice from the same state, and the two results were compared:

| Map | Ticks the same | Within 1/64 unit | State differs | Player tick, direct | Player tick, through lite |
|---|---|---|---|---|---|
| Cathedral | 240 | 1,195 of 1,200 | 0 ticks | 31,763 cycles | 44,734 |
| Island | 807 | 1,175 of 1,200 | 2 ticks | 55,838 | 65,049 |

The rest differ only by rounding. Of the ticks further off:
- **Two alternatives.** Most are pmove choosing between two slides that came out a hair apart.
  In a corner of the cathedral, the plain slide and the slide from a step up ended within 0.0003
  units of each other, and the other one won.
- **Curved ground.** On the island, a move along the ground's curve slides on through lite where
  pmove's own world stalled. The surface is bilinear, so it curves up off the plane pmove slides
  along. The walk's sweep starts a hair over it and stops at once, for all four bumps. The
  1/64-unit skin lets the player past.

The walk ROM's minute through lite gives the hash the bench's walk through lite had, on both maps:
the probes through the world, and water from the level, changed nothing there. On ww_2fort, where
the bench had never run, the walk through lite sank through the floor at tick 188 (5., above);
with that fixed it keeps to the direct walk's route, to the unit, for the whole minute.

**What it costs.** The lite path adds about 2,000 cycles a trace: 41% on the cathedral, 16% on
the island.
The hull walk is the same; the rest is lite's query (the swept box, the bodies, the bound),
the player's side of the trace, and the conversions to metres.

### The bench

`src/lite_bench.cpp` (`make lite-bench WALK_MAP=cathedral|island`) fills a simulator about
each of four cameras for ten seconds (the player walking alone is the walk ROM's, WALK.md):
- **The bodies.** Ten are thrown about the camera: four creatures (the game's 0.6 × 1.5 m
  capsule), four bolts (0.05 m spheres) and two crates (0.8 m cubes). Some start inside a pillar.
- **The player.** It walks the walk's script from the camera, through lite.
- **Drops.** Every second, one of the ten is dropped on the player from 2 m above it, or from
  under the ceiling if that is lower. A body put into the level's solid has no way out.

| Map | Mean | Median | p90 | Worst | CPU at 20 Hz | The player's share |
|---|---|---|---|---|---|---|
| Cathedral | 261,550 | 263,664 | 331,954 | 491,007 | 31% | 51,590 (6%) |
| Island | 259,340 | 253,874 | 319,098 | 554,722 | 30% | 60,534 (7%) |

Cycles per tick for the eleven, 800 ticks each, ARM at `-O3`:
- **Nothing is lost.** No body or player ends in the level's solid or under its ground.
- **They meet.** Across the four runs, bodies hit the player 210 times on the cathedral and 59 on
  the island. The player was stopped by a body 263 and 142 times.
- **The GBA and the PC agree bit for bit.**
- **Memory.** The simulator is 1,960 bytes for 16 bodies and the level's static slot, and the level
  is 116. Nothing is on the heap.

**Where it goes.** About 21 hull traces a tick for the ten, two a body: one meets the floor and
one slides on, and the player adds its own five or six. Island samples put 44% in the hull walk
and 18% in the ground's sweep. A body at rest still sweeps every tick, because lite has no
sleeping. A resting one that slept would cost nothing.

The island costs more than before the player came in (30%). With no friction, bodies that reach
a slope slide on: one camera's ten ended at the grid's edge, down the seabed, one of them at
12 m/s. Before the fix to the ground, the ground's every touch caught them. Sleeping and friction
are the cure.

**Known.** Bodies slide on slopes for good: lite has no friction. In a pile, a body that another
blocks at time 0 stops for the tick before its floor contact, and its velocity gathers gravity
until the pile moves; its position holds.

## Next steps

1. **Fix the GJK spike** in hop, or use the plane inflation narrowphase. Then the worst ticks
   come down to about 2.5× the mean.
2. **The simulator: lite, with the level as its traceable, and the player in it** (above).
   The walk ROM's player now moves through lite. Next, sleeping for resting bodies, and
   friction. Then creatures in the walk ROM: they need sprites to be seen.
3. **Memory.** A pool allocator sized for the game's bodies, in place of the heap, and a look at
   whether 77 KB fits beside the renderer's EWRAM.
4. **Run it on a Micro**, with the cathedral ROM. mGBA's timing is a model.

## Build and run

```sh
cd gba
make physics-bench   # GBA in mGBA, then the PC, then compare the hashes (HOP= for another hop)
```

This builds `build/physics.gba` and `build/physics_host`, runs the ROM headless with
`harness/mgba_bench`, saves its log in `build/physics_gba.txt`, and ends with "GBA and PC agree
bit for bit". Options:

| Variable | Default | What |
|---|---|---|
| `PHYS_ISA` | `arm` | `thumb` builds Thumb, with ARM multiply and fused-multiply hooks |
| `PHYS_OPT` | `-O3` | the optimisation level |
| `PHYS_FAST_DIV` | `1` | `0` keeps hop's own divide |
| `PHYS_FAST_SQRT` | `1` | `0` keeps hop's own root (the same results, slower); `1` needs `PHYS_FAST_DIV=1` |
| `PHYS_EXTRA` | | more compiler flags for both builds, such as `-DPHYS_ONLY='"translate_50ms"'` (one run), `-DPHYS_TRY='config.solver_iterations=4'` (a config change for every run), `-DPHYS_PROFILE_TICK=65` (profile one tick) or `-DDIV16_TESTS=1000000` |

To profile, run `build/mgba_bench --profile build/physics.gba OUTDIR 60000`. That samples the PC every
64 cycles between the ROM's PROFILE markers. Then `tools/profile.py build/physics.elf
OUTDIR/profile_NAME.txt` totals the samples by function. Samples can land on the veneer just
before a function. `tools/profile_lines.py` does the same by inlined function and by source
line, which shows where inside hop's large inlined functions the time goes.

| Path | What |
|---|---|
| `src/physics_bench.cpp` | the bench, for the GBA and the PC |
| `src/hf_bench.cpp` | hop's heightfield against `ground_trace.h`, for the GBA and the PC |
| `../extern/lite-godot/src/lite_world.h` | the level (hulls and ground) as a `hop::lite::traceable`: hop-godot's traceables, given this map |
| `src/lite_bench.cpp` | bodies and the player in a lite simulator, for the GBA and the PC |
| `../extern/lite-godot/gba/fixed16_gba.s`, `.h`, `.cpp` | ARM divide, root and multiply hooks for hop's fixed16, and their tests |
| `src/fixed16_sqrt.h` | the exact fixed16 root in C, for the ARM root's test |
| `src/gba.h` | registers, timers, mGBA's log and the stack check, shared with the renderer |
| `tools/profile.py` | totals PC samples by function |
| `tools/profile_lines.py` | totals PC samples by inlined function and source line |
