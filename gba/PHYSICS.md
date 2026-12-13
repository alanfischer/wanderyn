# Spike 0c: hop on the ARM7

Spike **0c** from the GBA port plan (`wizardwars/plans/gba_port.md`): run
[hop](https://github.com/alanfischer/hop)'s `demo_bounce` scene, with rotation off, on the GBA.
The question is whether the physics fits beside the renderer.

**Exit criterion:** a 20 Hz tick with 8 bodies takes 20% of the frame or less. That is 167,772
cycles of the 838,861 in a 50 ms tick at 16.78 MHz.

## Verdict

- **The full simulator misses at 20 Hz.** A mean tick takes 264k cycles, which is 32% of the CPU
  and 1.57× the budget. One tick in ten takes more than 351k.
- **At 10 Hz it meets 20% on the mean.** The worst tick is still 811k cycles (48 ms). Those ticks
  are rare, but each one would drop a frame.
- **`hop::lite` passes easily.** It is hop's translation-only simulator and needs no heap. It runs
  the same room in 33k cycles a tick (4%) at 20 Hz. However, lite only knows static boxes, so
  colliding with the world needs spike 0b's BSP hull trace.
- **Memory is the other cost.** The full simulator uses 85 KB of heap and a 9 KB stack. The
  renderer already uses 211 KB of EWRAM and a 4.4 KB IWRAM stack.

Every run below gives bit-for-bit the same final state on the GBA (in mGBA) and on a PC.
`make physics-bench` checks this each time.

## Results

ARM code at `-O3`, run from ROM (3/1 wait states), with hop's fixed16 divide replaced by an ARM
routine in IWRAM. Cycles are per tick, measured by the GBA's timers in mGBA.

| Run | Scene | Tick | Mean | Median | p90 | Worst | CPU |
|---|---|---|---|---|---|---|---|
| translate_50ms | bounce, no rotation | 50 ms | 264k | 254k | 351k | 818k | **32%** |
| translate_66ms | bounce, no rotation | 66 ms | 348k | 330k | 447k | 755k | 31% |
| translate_100ms | bounce, no rotation | 100 ms | 331k | 316k | 451k | 811k | **20%** |
| translate_16ms | bounce, no rotation | 16 ms | 188k | 170k | 264k | 462k | 70% |
| rotate_50ms | bounce, with rotation | 50 ms | 602k | 567k | 781k | 2,577k | 72% |
| grenades_50ms | 8 small spheres | 50 ms | 161k | 10k | 513k | 595k | 19% |
| translate_50ms_cheap | bounce, cheap settings | 50 ms | 266k | 263k | 325k | 407k | 32% |
| grenades_50ms_cheap | 8 small spheres, cheap | 50 ms | 121k | 144k | 229k | 376k | 14% |
| lite_bounce_50ms | bounce in `hop::lite` | 50 ms | 33k | 31k | 46k | 71k | **4%** |
| lite_bounce_100ms | bounce in `hop::lite` | 100 ms | 45k | 41k | 68k | 114k | 3% |

What the scenes are:

- **bounce** is `scenes::build_bounce` from hop's examples: a closed 6 m room and 7 moving bodies
  (a box, two capsules, an octahedron and three spheres) with 4 springs and ropes. The plan's
  "8 bodies" is about the same load. "No rotation" sets each body's inertia to zero.
- **grenades** is closer to a game's load. Eight 10 cm spheres are thrown at 6 m/s in the same
  room and bounce until they rest. The ticks fall into three phases:
  - in flight: about 255k cycles;
  - settling on the floor: up to 512k;
  - asleep: 10k.

  So the mean hides the peaks. In flight, each body costs 28k to 32k cycles a tick, so the 20%
  budget buys about five bodies in the air.
- **cheap** runs the full simulator with cheaper settings: Euler rather than Heun, 4 solver
  iterations rather than 16, plane inflation rather than GJK, and no angular integration. These
  trim the worst ticks but barely move the mean on bounce.
- **lite** is `examples/c64/bounce_scene.h`, the same room built for `hop::lite`, run here with
  fixed16.

For comparison, at 16 ms ticks the GBA's median is 170k cycles (10 ms). On the Amiga
port, the 68020 at 14 MHz takes 0.24M cycles for the same tick.

## What got it here

The mean cycles per tick of translate_50ms after each step:

| Step | Mean | CPU |
|---|---|---|
| Thumb from ROM, with GCC's 64-bit multiply and divide | 609k | 73% |
| ARM code (`smull`), `-O2` | 453k | 54% |
| Plus an IWRAM ARM divide via `HOP_FIXED16_DIV_RAW` | 276k | 33% |
| `-O3` | 264k | 32% |

In the Thumb build, `__muldi3` took 25% of the time and `__udivmoddi4` took 24%. Thumb-1 has no
long multiply, and the ARM7 has no divide instruction.

The divide, `gba_div16` in `src/fixed16_gba.s`, is a 32-step unrolled restoring divide. It gives
hop's exact result (`a·2¹⁶/b` truncated, saturating on zero), and the ROM checks that at boot
against hop's formula on 20,324 pairs. Quotients that overflow 32 bits take a slow path in C.

Tried and not kept:

| Change | Mean | Effect |
|---|---|---|
| `-Os` | 404k | +53% |
| Thumb at `-O3`, with ARM multiply, divide and fused hooks in IWRAM | 319k | +21% |
| hop's stack in EWRAM, to free IWRAM | 313k | +18% |
| Faster ROM wait states (2/1) | 260k | −1.5% |
| The hottest 16 KB of hop's code in IWRAM | 228k | −14% |

The last one helps, but IWRAM is what the renderer needs most.

Where the time goes now (`--profile`, translate_50ms):

| Function | Share |
|---|---|
| `test_solid` | 13% |
| `gba_div16`, with its veneer | 13% |
| `update_solid` | 12% |
| `iterate_contacts` | 7% |
| `find_solids_in_aa_box` | 6% |

No single hot spot is left. The cost is spread across sweeping each body against the others and
the walls.

## Memory

- **Heap: 85 KB** at peak, for the bounce scene, from `make_shared` bodies, shapes and hop's
  vectors. The renderer already uses 211 KB of EWRAM's 256 KB, so the two don't fit together
  as they are.
- **Stack: 8.9 KB.** The renderer's IWRAM stack is 4.4 KB, and running hop on an EWRAM stack
  costs 18%.
- `hop::lite` needs no heap. Its world is a fixed-size struct of a few KB.

## Hop versions

The bench needs a current hop checkout (tested at `bbaa742`). It uses:

- `examples/scenes.h`;
- the `HOP_FIXED16_*_RAW` and `HOP_FIXED16_FUSED` hooks;
- `HOP_THREAD_LOCAL`, for a bare-metal build.

The hop pinned under `extern/hop-godot/extern/hop` (`ae58b52`) is too old for all three, so
`make physics-bench` takes the checkout as `HOP=`.

## Next steps

1. **Choose the simulator.** Lite plus spike 0b's BSP hull trace fits the budget many times over.
   The full simulator would need about 1.6× less work at 20 Hz, or a 10 Hz tick with
   interpolation. Lite has open questions too: it doesn't rotate, and hop-godot would need to
   drive it.
2. **If it is the full simulator**, the levers are:
   - a reciprocal-plus-correction divide (about −9%);
   - a cheaper broadphase and sweep in hop itself, the largest share;
   - hot code in IWRAM, if the renderer can spare it (−14% for 16 KB);
   - a pool allocator sized for the game's bodies, in place of the heap.
3. **Run it on a Micro**, with the cathedral ROM. mGBA's timing is a model.

## Build and run

```sh
cd gba
make physics-bench HOP=/path/to/hop   # GBA in mGBA, then the PC, then compare the hashes
```

This builds `build/physics.gba` and `build/physics_host`, runs the ROM headless with
`harness/mgba_bench`, saves its log in `build/physics_gba.txt`, and ends with "GBA and PC agree
bit for bit". Options:

| Variable | Default | What |
|---|---|---|
| `PHYS_ISA` | `arm` | `thumb` builds Thumb, with ARM multiply and fused-multiply hooks |
| `PHYS_OPT` | `-O3` | the optimisation level |
| `PHYS_FAST_DIV` | `1` | `0` keeps hop's own divide |

To profile, run `build/mgba_bench --profile build/physics.gba OUTDIR 60000`. That samples the PC every
64 cycles between the ROM's PROFILE markers. Then `tools/profile.py build/physics.elf
OUTDIR/profile_NAME.txt` totals the samples by function. Samples can land on the veneer just
before a function.

| Path | What |
|---|---|
| `src/physics_bench.cpp` | the bench, for the GBA and the PC |
| `src/fixed16_gba.s`, `.h`, `.cpp` | ARM divide and multiply hooks for hop's fixed16, and their test |
| `src/gba.h` | registers, timers, mGBA's log and the stack check, shared with the renderer |
| `tools/profile.py` | totals PC samples by function |
