# native: the code the GBA and fx-CG50 builds share

Wanderyn's small-device engine, used by both the GBA build ([../gba](../gba/README.md)) and the
fx-CG50 port ([../cg50](../cg50/README.md)), and the game logic the Godot game shares with them
(the story), which it reaches through Wanderyn's own GDExtension (`godot/`). Neither build includes the other's files: each
includes these, and keeps only what its own platform has (start-up, screen, keys, clock, ARM
loops, build files). A change here reaches both builds.

Everything here is portable C++ (integer only on the devices, so every build draws the same pixels
and walks the same steps) or a PC-side tool. Shared game logic stays plain for the small targets:
no heap, no exceptions, no library beyond `<stdint.h>`, `<string.h>` and `<type_traits>`, and it
is templated on its scalar, so the devices run it in fixed point and Godot in float.
`gba/Makefile` and `cg50/Makefile` (and through it `cg50/CMakeLists.txt`) compile the device
code; `godot/build.sh` builds the extension.

| Path | What | Used by |
|---|---|---|
| `src/render.cpp`, `render.h`, `map.h` | the renderer and the map blob's layout | both (`RENDER_DEPTH` on the calculator) |
| `src/ground.cpp`, `ground.h` | the island's ground columns (C loops; the GBA ROM uses `gba/src/ground_arm.s`) | both (`GROUND_SMOOTH` on the calculator) |
| `src/hud.cpp`, `hud.h` | the HUD font and the frame-rate text (`hud::tenths`) | both |
| `src/flight.h` | turning, looking and flying | the renderer ROM, the walk ROM, the calculator |
| `src/walk_player.h` | the player's world: level, tick, the eye between ticks, ticks due a frame | the walk ROM and its PC check, the calculator |
| `src/walk_script.h` | the player's numbers, start and test script | the walk ROM, the lite bench, the calculator |
| `src/lite_world.h`, `hull_blob.h`, `ground_trace.h` | the level as a `hop::lite` traceable: the map's hulls and its ground | the walk, the benches, the calculator |
| `src/story.h` | the story's steps and what moves it on: it sees the player, the soldiers, the story points and the golem, and says who speaks, who walks where and when the cathedral loads | the Godot game (through `godot/`), the calculator |
| `src/cast.h`, `angle.h` | a map's things on a native build: the story's soldiers (where the map puts them, the story's commands carried out, what the story sees of them), its props and its fires | the calculator |
| `src/sprites.cpp`, `sprites.h` | sprites at the screen's own resolution over the scaled-up frame, fogged and (with `RENDER_DEPTH`) hidden behind what is nearer | the calculator |
| `src/resources.h` | the resource pack: assets kept beside a build rather than in it (the calculator's `Wanderyn.res`) | the calculator |
| `godot/` | Wanderyn's GDExtension: `WanderynStory`, the story for GDScript (`scripts/story_manager.gd`), into `addons/wanderyn/bin` | the Godot game |
| `tests/run.sh` | plays the story through on the PC (`tests/test_story.cpp`) | |
| `src/host_file.h` | reading a file on the PC | the PC renderers, walk check, map tools, the calculator's simulator |
| `tools/convert.py`, `ground.py` | BSP + WAD (and the island's terrain) to the map blob, with its story points and soldiers, `--big-endian` for the calculator | both |
| `tools/render_sprites.gd` | renders the sprite sheets (`assets/sprites/Soldier/`, `Props/`, `Fire/`) from the game's scenes in Godot: run it again when a model changes, or add a scene to it for more | |
| `tools/sprites.py` | sprite sheets to sprite data, 15 colours a sheet, `--big-endian` for the calculator | the calculator |
| `tools/resources.py` | blobs into a resource pack, `--big-endian` for the calculator | the calculator |
| `tools/convert_hulls.py` | BSP to the collision hull blob, `--big-endian` for the calculator | both |
| `tools/grow_ground.cpp` | bakes the floor each hull walks on into the blob | both |
| `tools/gen_tables.py` | sine and reciprocal tables (`tables.h`) | both |
| `tools/contact_sheet.py` | tiles frames into one PNG | both |
| `pc/main.cpp` | the renderer on a PC, writing frames (`gba/`'s `make shots`, `make island-shots`) | the GBA build |
| `pc/path_render.cpp` | frames along a path, for `gba/tools/path_gif.py` | the GBA build |
| `maps.mk` | the maps' sources and the island's sky, fog and convert options | `gba/Makefile`, `cg50/Makefile` |

The details of each piece are in the GBA build's notes, where they were worked out: the renderer
in [../gba/README.md](../gba/README.md), the ground in [../gba/ISLAND.md](../gba/ISLAND.md), the
traces in [../gba/TRACE.md](../gba/TRACE.md) and [../gba/PHYSICS.md](../gba/PHYSICS.md), the walk
in [../gba/WALK.md](../gba/WALK.md).
