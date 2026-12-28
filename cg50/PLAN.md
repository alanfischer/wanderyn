# From the island and cathedral demo to the full port, and Wizard Wars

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
| `extern/lite-godot/src/render.cpp`, `hud.cpp` | **As is.** The demo builds them unchanged. The ARM span (`span_arm.s`) is off on the SH4, which uses the C++ span |
| `extern/lite-godot/src/ground.cpp` | **Done.** The C ground loop (the SH4's) reads any grid size and draws sea off the grid, for the trimmed island, and with `RENDER_DEPTH` draws over BSP pixels it is nearer than; the GBA's ARM loop has a coarser depth of its own |
| pmove (`src/pmove.h`, `src/pmove_world.h`) | **As is**, in the game's walk (`extern/lite-godot/src/walk.cpp`) |
| hop::lite, `lite_world.h`, `hull_blob.h`, `walk_script.h` | **As is.** hop's portable fixed16 divide stands in for `fixed16_gba`'s ARM one (libgcc's 64-bit divide on the SH4: the first thing to speed up if the tick is slow) |
| `extern/lite-godot/tools/convert.py` | **Done:** `--big-endian`, now with the ground too, and `--ground-trim` |
| `extern/lite-godot/tools/convert_hulls.py` | **Done:** `--big-endian` |
| `extern/lite-godot/tools/gen_tables.py` | As is (it writes C source, which has no byte order) |
| The ground's hulls (hop-godot's `grow_ground`) | **Done:** they're in the map blob, and `--big-endian` swaps them |
| `crt0.s`, `gba.ld`, `gba.h` | GBA only. Their jobs belong to gint and `platform_gint.cpp` |
| `flight.h`, `walk_player.h`, `hud::tenths`, `maps.mk`, `host_file.h` | **Shared:** in `native/`, so both builds use one copy |

One codebase, not two: anything both builds need lives in `native/` and both use it, the game
itself included (`native/wanderyn/game.cpp`, which the GBA runs too); `gba/` and `cg50/` keep only what
their own platform has (on the calculator its screen, keys, clock and CMake build), and neither
includes the other. A GBA-only file that the full port needs moves to
`native/` when the port gets to it, rather than being copied.

## The platform layer

`extern/lite-godot/src/platform.h` is that layer, kept small and shared with the GBA: the frame the renderer
draws into and `present()`, the sprites (`sprites_ahead()`, `frame_drawn()`), the map's palette, the views, the player's actions
and the key help, a clock, texture RAM and the resource pack. The game uses nothing else. On the
calculator `src/cg50.cpp` answers it (the screen, the views, the key help), on gint's VRAM, keys
and clock (`src/platform_gint.cpp`). The full port adds:

- **A frame budget clock** on gint's timers, with the overclock as a setting.
- **Saves** through gint's BFile wrappers (settings and progress in the storage memory).
- **The OS menu**: MENU already goes back to the calculator and returns. Anything that holds
  the display (DMA) has to finish first; gint handles that in `gint_osmenu()`.

The PC simulator (`sim/main.cpp`) answers it the same way, on `src/cg50.cpp` too, so every step
can be checked on a PC first, and big-endian under qemu (`make sim-be`).

## Order of work

1. **Run the demo on the calculator:** done for the flying demo.
2. **Walk the cathedral:** done. The GBA walk's player (`extern/lite-godot/src/walk_player.h`) on `platform.h`, the hulls
   big-endian, and `make sim-be` checks the walk bit for bit as well as the frames. Next on the
   calculator: read the HUD's R and T for each view, at 116 MHz and at the F4 overclock. Those
   decide the default view and whether the tick needs a faster divide.
3. **Big-endian blobs for the rest:** done: the ground's hulls were the last.
4. **The island:** done in the simulator. The demo starts on the island at the game's start
   and loads the cathedral at the game's exit. The ground is trimmed to the island's 256 × 256
   cells to fit the 2 MB add-in (`convert.py --ground-trim`), and the C ground loop draws sea
   off the grid. Next on the calculator: the island's frame rate. On the GBA the island ran at
   about 63% of the cathedral's speed, which would put BIG view at about 15 to 16 fps.
   The buildings and the terrain are depth tested (`RENDER_DEPTH`, calculator only): hills
   hide buildings. On the GBA it would cost an estimated 3 to 4% of the frame and doesn't fit
   as is: the 38 KB buffer would just fit in the game ROM's free EWRAM (39 KB), but the ARM span
   and ground loops would have to write it, and IWRAM has 44 bytes left.
   The terrain is smoothed (`GROUND_SMOOTH`, calculator only): heights blend between cells and
   colours are dithered between them, so the 0.8 m cells no longer show as blocks. Finer cells
   (0.4 m, about 590 KB more) would need the ground loaded from a file.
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

- **The island hasn't run on hardware yet.** The cathedral runs on a calculator, flying and
  walking (25 fps walking in BIG view). The island builds for the SH4 with no warnings and is
  checked on a PC and big-endian under qemu.
- **The 2 MB add-in limit.** Both maps leave about 340 KB. The full port's other maps and
  assets will have to load from files in the storage memory (gint's BFile) rather than be
  linked into the add-in.
- **The cost of a full-screen update.** gint sends the 396 × 224 VRAM (177 KB) to the display
  every frame. The HUD's R times the render alone, so the frame rate against R tells how much
  of the frame the blit takes.
- **Byte order everywhere a blob is read in place.** The map and hull blobs are done and proven;
  every other blob needs the same treatment and the same bit-for-bit check.
- **hop's heap use** (`shared_ptr`, growing scratch space): roomier than the GBA's EWRAM, but
  the same fix applies: build each scene once at map load and cap capacities.
- **Memory access speed.** The GBA keeps the renderer's hot code and buffers in fast IWRAM.
  The SH4's on-chip memories (ILRAM, XRAM, YRAM, all small) play that part if profiling says
  the caches aren't enough.
