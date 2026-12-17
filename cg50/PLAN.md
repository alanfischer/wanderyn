# From the cathedral demo to the full port, and Wizard Wars

The GBA work was built to be carried: an integer renderer that reads its map in place, a
fixed-point player move (pmove-godot's `src/pmove.h`), hop::lite for collision, and Python
converters that do the heavy lifting offline. The fx-CG50 is a kinder target than the GBA in
almost every way, so the plan is mostly to reuse that code, not to rewrite it.

## The machine, against the GBA

| | GBA | fx-CG50 (with gint) |
|---|---|---|
| CPU | ARM7, 16.78 MHz | SH4 (SH7305), 116 MHz; 232 MHz overclocked |
| Byte order | little-endian | **big-endian** |
| Screen | 240 × 160, 15-bit | 396 × 224, 16-bit |
| RAM a game can use | 256 KB EWRAM + 32 KB IWRAM | 491 KB static, plus malloc |
| Code and data | 32 MB cart, read in place | the add-in, read in place (gint maps 2 MB) |
| Input | D-pad and 6 buttons | D-pad and about 45 keys |
| Sound | yes | none |
| Link | link cable, wireless adapter | 3-pin serial and USB |

## What carries over

| Piece | Fate |
|---|---|
| `gba/src/render.cpp`, `hud.cpp` | **As is.** The demo builds them unchanged. The ARM span (`span_arm.s`) is off on the SH4, which uses the C++ span |
| `gba/src/ground.cpp` | Builds as is; its hulls need a big-endian converter (below) |
| pmove (`src/pmove.h`, `src/pmove_lite.h`) | Should build as is: fixed16, header-only |
| hop::lite and `lite_world.h` | Should build as is. The ARM paths in `fixed16_gba` are swapped for the portable ones |
| `tools/convert.py` | **Done:** `--big-endian` |
| `tools/gen_tables.py` | As is (it writes C source, which has no byte order) |
| Hull and trace blobs (`hull_blob.h`, `tracedata.s`, the ground's hulls from hop-godot's `grow_ground`) | Need big-endian output, like the map blob |
| `crt0.s`, `gba.ld`, `gba.h`, `main_gba.cpp` | GBA only. Their jobs belong to gint and a new `platform_gint.cpp` |

## The platform layer

`cg50/src/platform.h` is that layer, kept small: the 396 × 224 VRAM and `present()`, held keys
as bits, and a microsecond clock. The demo uses nothing else. The full port adds:

- **A frame budget clock** on gint's timers, with the overclock as a setting.
- **Saves** through gint's BFile wrappers (settings and progress in the storage memory).
- **The OS menu**: MENU already goes back to the calculator and returns. Anything that holds
  the display (DMA) has to finish first; gint handles that in `gint_osmenu()`.

The PC simulator (`sim/main.cpp`) implements the same header, so every step can be checked on a
PC first, and big-endian under qemu (`make sim-be`).

## Order of work

1. **Run the demo on the calculator** and read the HUD: frames a second and renderer
   milliseconds for each view, at 116 MHz and at the F4 overclock. These are the first real
   numbers, and they decide the default view.
2. **Big-endian blobs for the rest:** `--big-endian` for the hull and trace blobs and the
   ground. Extend `make sim-be` to compare traces and the walk, as it compares frames now.
3. **Walk the cathedral:** port `walk_main.cpp` onto `platform.h` (renderer, trace and pmove
   in one frame), with the gint and PC builds side by side.
4. **The island:** the ground renderer and its hulls, on the larger screen.
5. **The full Wanderyn port:** game logic on top, using the extra RAM for what the GBA couldn't
   hold, and the keypad for what the D-pad couldn't reach.

## Wizard Wars, long term

Wizard Wars is a Godot 4 game in GDScript, so it doesn't port as code. The route is the one
`wizardwars/plans/gba_port.md` lays out for the GBA, with the calculator in place of the GBA:
a new C++ engine (renderer, hop, fixed-point hull trace, pmove) under a port of the game rules,
with models rendered offline to sprites. Everything Wanderyn's port builds is that engine's
first half. What the calculator changes in that plan:

- **More room for the bigger maps**, and a CPU several times faster, so open maps like
  ww_2fort's courtyard are less of a worry than on the GBA.
- **Controls get easier:** keys for strafe, look and each spell, not chords on Select.
- **Multiplayer gets harder:** no wireless adapter. The 3-pin serial cable links two
  calculators; going online would mean a bridge on the serial or USB port, which nobody has
  built for gint yet as far as I know. Bots first.
- **No sound.**

## Risks

- **Not yet run on hardware.** The demo builds for the SH4 with no warnings and is checked on a
  PC and big-endian under qemu, but nothing has run it on a calculator yet.
- **The cost of a full-screen update.** gint sends the 396 × 224 VRAM (177 KB) to the display
  every frame. The demo times the blit separately from the render (`demo::last_frame()`), so
  the first run tells how much of the frame it takes.
- **Byte order everywhere a blob is read in place.** The map blob is done and proven; every
  other blob needs the same treatment and the same bit-for-bit check.
- **hop's heap use** (`shared_ptr`, growing scratch space): roomier than the GBA's EWRAM, but
  the same fix applies: build each scene once at map load and cap capacities.
- **Memory access speed.** The GBA keeps the renderer's hot code and buffers in fast IWRAM.
  The SH4's on-chip memories (ILRAM, XRAM, YRAM, all small) play that part if profiling says
  the caches aren't enough.
