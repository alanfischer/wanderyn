# native: the code the GBA and fx-CG50 builds share

Wanderyn's small-device engine, used by both the GBA build ([../gba](../gba/README.md)) and the
fx-CG50 port ([../cg50](../cg50/README.md)), and the C++ of the game logic the Godot game shares
with them (the story, made from its GDScript by `tools/gdsub.py`). Neither build includes the other's files: each
includes these, and keeps only what its own platform has (start-up, screen, keys, clock, ARM
loops, build files). A change here reaches both builds.

Everything here is portable C++ (integer only on the devices, so every build draws the same pixels
and walks the same steps) or a PC-side tool. Shared game logic stays plain for the small targets:
no heap, no exceptions, no library beyond `<stdint.h>`, `<string.h>` and `<type_traits>`, and it
is templated on its scalar, so the devices run it in fixed point and the tests in float too.
`gba/Makefile` and `cg50/Makefile` (and through it `cg50/CMakeLists.txt`) compile it.

| Path | What | Used by |
|---|---|---|
| `src/render.cpp`, `render.h`, `map.h` | the renderer and the map blob's layout | both (`RENDER_DEPTH`, `RENDER_WIDE` for 240 columns and `RENDER_LIGHT` for lightmaps on the calculator) |
| `src/ground.cpp`, `ground.h` | the island's ground columns (C loops; the GBA ROM uses `gba/src/ground_arm.s`) | both (`GROUND_SMOOTH`, and `RENDER_WIDE`, on the calculator) |
| `src/hud.cpp`, `hud.h` | the HUD font and the frame-rate text (`hud::tenths`) | both |
| `src/flight.h` | turning, looking and flying | the renderer ROM, the walk ROM, the calculator |
| `src/walk_player.h` | the player's world: level, tick, the eye between ticks, ticks due a frame | the walk ROM and its PC check, the calculator |
| `src/walk_script.h` | the player's numbers, start and test script | the walk ROM, the lite bench, the calculator |
| `src/lite_world.h`, `hull_blob.h`, `ground_trace.h` | the level as a `hop::lite` traceable: the map's hulls and its ground | the walk, the benches, the calculator |
| `src/story_gen.h` | the story's steps and what moves it on, made by `tools/gdsub.py` from `scripts/story/story.gd` (which Godot runs itself): edit that, not this | the calculator |
| `src/story.h` | the story's host (`scripts/story/story_host.gd`'s twin): what the story sees (the player, the soldiers, the story points, the golem) and the commands it gives (who speaks, who walks where, when the cathedral loads) | the calculator |
| `src/darkling_gen.h` | what a darkling decides, made by `tools/gdsub.py` from `scripts/darkling/darkling_brain.gd` (which Godot runs itself): edit that, not this. With `--forward`, gdsub writes its host too, from `darkling_brain_host.gd`: each function hands on to the C++ body's of the same name | the calculator |
| `src/golem_gen.h` | what the golem decides, made the same way from `scripts/golem/golem_brain.gd` (which Godot's `golem.gd` runs) | the calculator |
| `src/pickup_gen.h`, `weapon_gen.h`, `health_gen.h` | when a pickup can be taken, a weapon's swing and blow, and how a blow lands on a creature's health, made by `tools/gdsub.py` from `scripts/brains/` (which Godot's `item.gd`, `weapon.gd` and `creature.gd` run): edit those, not these; their hosts are written the same way | the calculator |
| `src/cast.h`, `angle.h` | a map's things on a native build: the story's soldiers (where the map puts them, the story's commands carried out, what the story sees of them), its darklings' and golem's bodies, its props and its fires, and the player's oar, sword or crossbow, with its bolts and the golem's rocks | the calculator |
| `src/sprites.cpp`, `sprites.h` | sprites at the screen's own resolution over the scaled-up frame, fogged and (with `RENDER_DEPTH`) hidden behind what is nearer | the calculator |
| `src/resources.h` | the resource pack: assets kept beside a build rather than in it (the calculator's `Wanderyn.res`): sprite sheets and pictures | the calculator |
| `tools/gdsub.py` | a subset of GDScript to C++ (below) | the story |
| `tests/run.sh` | checks every `*_gen.h` is up to date, and plays the story's scenarios (`tests/story/`) and random ones through its C++ in float and Q16 and, with Godot, through `story.gd`, and the game objects' brains (`tests/brains/`, the darkling's, the golem's and the small ones) through their C++ and GDScript: all must say the same | |
| `src/host_file.h` | reading a file on the PC | the PC renderers, walk check, map tools, the calculator's simulator |
| `tools/convert.py`, `ground.py` | BSP + WAD (and the island's terrain) to the map blob, with its story points and soldiers, `--big-endian` and `--lightmaps` for the calculator | both |
| `tools/render_sprites.gd` | renders the sprite sheets (`assets/sprites/Soldier/`, `Darkling/`, `Golem/`, `Props/`, `Fire/`) from the game's scenes in Godot: run it again when a model changes, or add a scene to it for more | |
| `tools/sprites.py` | sprite sheets to sprite data, 15 colours a sheet, `--big-endian` for the calculator | the calculator |
| `tools/image.py` | a picture (the credits' screens) to 16 colours for the resource pack, `--big-endian` for the calculator | the calculator |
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

## gdsub: GDScript for the native builds

The story is game logic, which a game wants to change often and try at once in Godot, but the GBA
and the calculator have no Godot. So it is written once, in GDScript (`scripts/story/story.gd`),
and `tools/gdsub.py` turns it into C++ for them:

```sh
python3 native/tools/gdsub.py scripts/story/story.gd native/src/story_gen.h --namespace story
```

Godot runs `story.gd` as it is: no extension to build, and an edit shows at the next run. The
script keeps to a subset of GDScript that C++ can say the same way: enums, constants, typed
variables and functions, `if`, `match`, `while`, `for` over a `range()`, and arithmetic on ints
and floats. `gdsub.py`'s own docstring lists it; anything else (`Vector3`, arrays, strings,
signals, `await`, nodes) is refused with the file and line, so the script can't quietly step
outside it.

A script extends a host by path (`extends "story_host.gd"`). The host is what the script can
see and do, and it is the only part written twice: once in GDScript for Godot, and once in C++
(`src/story.h`), where the script becomes a class template over it (`Story<host>`) and calls
the host's functions by the same names. A host keeps to what only the game can know or do, so
that the logic, and with it most of what could differ, stays in the one script. The host also
chooses what the script's floats are: `src/story.h` makes them whole millimetres, so the story
runs in integers on the devices, and in Godot they are metres.

Two copies of a host could still drift apart, so `tests/run.sh` plays the same scenarios through
both: the hand-written ones in `tests/story/`, whose traces were taken from the C++ story that
was here before it, and a few hundred random ones (`tests/story_fuzz.py`), on a grid where float,
double and Q16 distances are all exact, so the builds agree even on a tie. `tests/gdsub/` runs a
sample of every construct in the subset through Godot and C++, and `tests/gdsub/errors.py` checks
that what is outside it is refused.

The tool knows nothing of the story: another script, with its own host, goes through it the
same way, and each object of the class it makes is one instance of the script, with its own
variables. The darklings' brain does (`scripts/darkling/darkling_brain.gd`, `src/darkling_gen.h`):
its host is the darkling's body, Godot's `scripts/darkling.gd` and `cast.h`'s here, so each
darkling has a brain object of its own; its floats are thousandths, metres as millimetres and
seconds as milliseconds. The golem's brain is the same kind (`scripts/golem/golem_brain.gd`,
`src/golem_gen.h`). So do the small rules in `scripts/brains/`: when something lying in
the world can be picked up (by a live toucher who takes it, a second after it was dropped, and
back after its respawn time if it has one), a weapon's one blow at a time, and a creature's
health. What taking a pickup means stays the game's (a weapon held, a spell learnt, mana
poured), so another game's pickups can use the same brain with a body of their own. The subset grows as a script needs it. A real times a real is refused for now,
because a host's real may be a plain integer; a fixed-point real type would allow it. Vectors
would come next, as a type the host gives.

