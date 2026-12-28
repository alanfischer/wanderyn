# native: the game the GBA and fx-CG50 builds share

Wanderyn on small machines, in two parts:

- `engine/` is a small engine any game could use: the frame loop, the renderer, the walk, bodies
  moved by pmove, shots, sprites, the HUD. It includes nothing of a game's but its
  `player_config.h` (`tests/run.sh` checks that it compiles without one).
- `wanderyn/` is this game on it: the island and the cathedral, the cast, the credits, and the C++
  `tools/gdsub.py` makes of the GDScript the Godot game runs.

The GBA build ([../gba](../gba/README.md)) and the fx-CG50 port ([../cg50](../cg50/README.md)) each
run this same game; neither includes the other's files.

The engine has two sides, both plain functions defined once. `engine/app.h` is what it needs of a
game: a tick of the game's things, the player's attack, the frame's sprites, what is being said, and
a screen in place of the world (the credits). `engine/loop.h` is what a game calls: load a map,
begin it, where the player is.

The other side, the machine, is reached only through `engine/platform.h`, which each build fills in, and
nothing else of either build is here:

| Asks the platform for | fx-CG50 (`cg50/src/cg50.cpp`, on `platform_gint.cpp` or the simulator) | GBA (`gba/src/platform_gba.cpp`) |
|---|---|---|
| the frame the renderer draws into, and showing it (`frame`, `present`) | an array in RAM, scaled up onto the 396 × 224 RGB565 screen | mode 4's hidden page, flipped at the vertical blank |
| the map's palette (`set_palette`) | an RGB565 table for the scaling | the GBA's palette registers |
| the views (`num_views`, `view_of`, `show_view`) | BIG, GBA, FAST | HALF (rows shown twice), BAR, FULL |
| the sprites (`sprites_ahead` before the render, `frame_drawn` after it) | drawn in software at the screen's resolution over the scaled-up frame, behind what is nearer (its depth) | drawn in software into the frame before the HUD, through masks of what the renderer's walk left open when it reached each sprite's leaf, matched to the map's palette (`gba/src/sprites_gba.h`) |
| the player's actions (`actions`) and the key help (`help`) | a key each | the D-pad, A, B, L, R, Start, and Select chords |
| the clock (`ticks`, `ticks_to_us`) | a TMU through gint | timers 2 and 3, counting CPU cycles |
| fast RAM for a map's textures (`texture_ram`) | none: the caches serve them in place | 80 KB of EWRAM |
| the resource pack (`resource_index`, `load_resource`, `free_ram`) | `Wanderyn.res` beside the add-in, read into RAM | in the cartridge, read in place |

They are plain functions, each defined once by the build's own file: no virtual calls, so the
layer costs nothing on a 16 MHz ARM. Each build keeps what only its machine has: start-up, the
screen, keys, clock, its ARM loops (the GBA's span, ground and fixed-point divide), where its
memory goes (the GBA's linker script) and its build files. A change here reaches both builds.

Everything here is portable C++ (integer only on the devices, so every build draws the same pixels
and walks the same steps) or a PC-side tool. Shared game logic stays plain for the small targets:
no heap, no exceptions, no library beyond `<stdint.h>`, `<string.h>` and `<type_traits>`, and the
story is templated on its scalar, so the devices run it in fixed point and the tests in float too.
`gba/Makefile` and `cg50/Makefile` (and through it `cg50/CMakeLists.txt`) compile it.

| Path | What | Used by |
|---|---|---|
| `engine/loop.cpp`, `loop.h` | the frame loop: actions, the 20 Hz world tick, walking and flying, views and cameras, drawing between ticks, the HUD; loading a map and its sprite sheets | both |
| `engine/app.h` | what the loop needs of a game (above) | the game, filling it in |
| `engine/space.h`, `floor.h`, `angle.h` | integer distances, directions, turning, dice; the floor under a place | the cast |
| `engine/mover.h` | a creature's body in the player's world, moved by pmove; lines of sight | the cast |
| `engine/shots.h` | what is thrown or fired: its flight, what it meets, its burst | the cast |
| `engine/vec.h` | what a script's `Vector3` is in its C++ | the cast |
| `engine/draw_list.h`, `caption.h` | a frame's sprites, sorted; a spoken line, wrapped and paged | the cast |
| `wanderyn/game.cpp`, `game.h` | the game: the island and the cathedral and the way between them, the story told and its cast, the credits | both |
| `wanderyn/player_config.h` | how fast the player walks, runs, jumps and falls | the walk |
| `engine/platform.h` | what the game needs of a machine (above) | both, each filling it in |
| `engine/walk.cpp`, `walk.h` | the player between frames, and the walk's check (`walk::script_hash`, WALK_HASH) | both, and the PC's checks |
| `engine/render.cpp`, `render.h`, `map.h` | the renderer and the map blob's layout | both (`RENDER_DEPTH`, `RENDER_WIDE` for 240 columns and `RENDER_LIGHT` for lightmaps on the calculator) |
| `engine/ground.cpp`, `ground.h` | the island's ground columns (C loops; the GBA uses `gba/src/ground_arm.s`), and for the GBA's sprites the ground's top in each column nearer than a depth (`watch`) | both (`GROUND_SMOOTH`, and `RENDER_WIDE`, on the calculator) |
| `engine/hud.cpp`, `hud.h` | the HUD font and the frame-rate text (`hud::tenths`) | both |
| `engine/flight.h` | turning, looking and flying | the game |
| `engine/walk_player.h` | the player's world: level, tick, the eye between ticks; and which simulator (hop::lite with room for `WALK_BODIES`, 24, of the player's and the cast's bodies, or full hop with `WALK_HOP`) | the walk, the cast |
| `engine/walk_script.h` | the player's start and input, and the walk's test script | the walk |
| `engine/lite_world.h`, `hull_blob.h`, `ground_trace.h` | the level as a `hop::lite` traceable: the map's hulls and its ground | the walk, the cast |
| `wanderyn/story_gen.h` | the story's steps and what moves it on, made by `tools/gdsub.py` from `scripts/story/story.gd` (which Godot runs itself): edit that, not this | the game |
| `wanderyn/story.h` | the story's host (`scripts/story/story_host.gd`'s twin): what the story sees (the player, the soldiers, the story points, the golem) and the commands it gives (who speaks, who walks where, when the cathedral loads) | the game |
| `wanderyn/darkling_gen.h` | what a darkling decides, made by `tools/gdsub.py` from `scripts/darkling/darkling_brain.gd` (which Godot runs itself): edit that, not this. With `--forward`, gdsub writes its host too, from `darkling_brain_host.gd`: each function hands on to the C++ body's of the same name | the cast |
| `wanderyn/golem_gen.h` | what the golem decides, made the same way from `scripts/golem/golem_brain.gd` (which Godot's `golem.gd` runs) | the cast |
| `wanderyn/pickup_gen.h`, `weapon_gen.h`, `health_gen.h`, `crossbow_gen.h` | when a pickup can be taken, a weapon's swing and blow, how a blow lands on a creature's health, and what a crossbow's bolt does, made by `tools/gdsub.py` from `scripts/brains/` (which Godot's `item.gd`, `weapon.gd`, `creature.gd` and `bolt.gd` run): edit those, not these; their hosts are written the same way | the cast |
| `wanderyn/cast.h` | a map's things on a native build: the story's soldiers (where the map puts them, the story's commands carried out, what the story sees of them), its darklings' and golem's bodies, its props and its fires, the player's oar, sword or crossbow, with its bolts and the golem's rocks, and the sprites and spots they show as | the game |
| `engine/sprites.cpp`, `sprites.h` | the sprite sheets; where a sprite or a spot (a bolt, a rock, a burst) lands on the screen (`place`, `place_spot`); the scaling of a frame onto the screen (`raster`, through a platform's plotter); and drawing them in software at the screen's own resolution over the scaled-up frame, fogged and (with `RENDER_DEPTH`) hidden behind what is nearer | the game; `place`, `place_spot` and `raster`, both; the drawing, the calculator |
| `engine/resources.h` | the resource pack: assets kept beside a build rather than in it (the calculator's `Wanderyn.res`): sprite sheets and pictures | the game |
| `tools/gdsub.py` | a subset of GDScript to C++ (below) | the story, the cast |
| `tests/run.sh` | checks every `*_gen.h` is up to date, and plays the story's scenarios (`tests/story/`) and random ones through its C++ in float and Q16 and, with Godot, through `story.gd`, and the game objects' brains (`tests/brains/`, the darkling's, the golem's and the small ones) through their C++ and GDScript: all must say the same | |
| `engine/host_file.h` | reading a file on the PC | the PC tools, the calculator's simulator |
| `tools/convert.py`, `ground.py` | BSP + WAD (and the island's terrain) to the map blob, with its story points and soldiers, `--big-endian` and `--lightmaps` for the calculator | both |
| `tools/render_sprites.gd` | renders the sprite sheets (`assets/sprites/Soldier/`, `Darkling/`, `Golem/`, `Props/`, `Fire/`) from the game's scenes in Godot: run it again when a model changes, or add a scene to it for more | |
| `tools/sprites.py` | sprite sheets to sprite data, 15 colours a sheet: `--big-endian` for the calculator | both |
| `tools/image.py` | a picture (the credits' screens) to 16 colours for the resource pack, `--big-endian` for the calculator | both |
| `tools/resources.py` | blobs into a resource pack, `--big-endian` for the calculator | the calculator |
| `tools/convert_hulls.py` | BSP to the collision hull blob, `--big-endian` for the calculator | both |
| `tools/axes.py` | the turn from a BSP's axes to Godot's | `convert.py`, `convert_hulls.py` |
| `tools/grow_ground.cpp` | bakes the floor each hull walks on into the blob | both |
| `tools/gen_tables.py` | sine and reciprocal tables (`tables.h`) | both |
| `tools/contact_sheet.py` | tiles frames into one PNG | both |
| `pc/main.cpp` | the renderer on a PC, writing each of a map's cameras as a frame (`gba/`'s `make shots`) | the GBA build |
| `pc/walk_hash.cpp` | the walk's check on a PC, for `gba/`'s `make check` to hold the GBA's against | the GBA build |
| `wanderyn/check_places.h` | where the checks' scripts put the camera, and the frames they save | `gba/`'s `make check`, the calculator's simulator |
| `wanderyn/maps.mk` | the maps' sources, the island's sky, fog and convert options, the sprite sheets, and hop's and pmove's y-up flags | `gba/Makefile`, `cg50/Makefile` |

The details of each piece are in the GBA build's notes, where they were worked out: the renderer
in [../gba/RENDERER.md](../gba/RENDERER.md), the ground in [../gba/ISLAND.md](../gba/ISLAND.md),
the traces in [../gba/TRACE.md](../gba/TRACE.md) and [../gba/PHYSICS.md](../gba/PHYSICS.md), the
walk in [../gba/WALK.md](../gba/WALK.md). They were written with benchmark ROMs that have since
been removed for the game ROM; their numbers stand as measured then.

## gdsub: GDScript for the native builds

The story is game logic, which a game wants to change often and try at once in Godot, but the GBA
and the calculator have no Godot. So it is written once, in GDScript (`scripts/story/story.gd`),
and `tools/gdsub.py` turns it into C++ for them:

```sh
python3 native/tools/gdsub.py scripts/story/story.gd native/wanderyn/story_gen.h --namespace story
```

Godot runs `story.gd` as it is: no extension to build, and an edit shows at the next run. The
script keeps to a subset of GDScript that C++ can say the same way: enums, constants, typed
variables and functions, `if`, `match`, `while`, `for` over a `range()`, and arithmetic on ints
and floats, and `Vector3`s, whose `x`, `y` and `z` can
be read but not written. `gdsub.py`'s own docstring lists it; anything else (arrays, strings,
signals, `await`, nodes) is refused with the file and line, so the script can't quietly step
outside it.

A script extends a host by path (`extends "story_host.gd"`). The host is what the script can
see and do, and it is the only part written twice: once in GDScript for Godot, and once in C++
(`wanderyn/story.h`), where the script becomes a class template over it (`Story<host>`) and calls
the host's functions by the same names. A host keeps to what only the game can know or do, so
that the logic, and with it most of what could differ, stays in the one script. The host also
chooses what the script's floats are: `wanderyn/story.h` makes them whole millimetres, so the story
runs in integers on the devices, and in Godot they are metres.

Two copies of a host could still drift apart, so `tests/run.sh` plays the same scenarios through
both: the hand-written ones in `tests/story/`, whose traces were taken from the C++ story that
was here before it, and a few hundred random ones (`tests/story_fuzz.py`), on a grid where float,
double and Q16 distances are all exact, so the builds agree even on a tie. `tests/gdsub/` runs a
sample of every construct in the subset through Godot and C++, and `tests/gdsub/errors.py` checks
that what is outside it is refused.

The tool knows nothing of the story: another script, with its own host, goes through it the
same way, and each object of the class it makes is one instance of the script, with its own
variables. The darklings' brain does (`scripts/darkling/darkling_brain.gd`, `wanderyn/darkling_gen.h`):
its host is the darkling's body, Godot's `scripts/darkling.gd` and `cast.h`'s here, so each
darkling has a brain object of its own; its floats are thousandths, metres as millimetres and
seconds as milliseconds. The golem's brain is the same kind (`scripts/golem/golem_brain.gd`,
`wanderyn/golem_gen.h`). So do the small rules in `scripts/brains/`: when something lying in
the world can be picked up (by a live toucher who takes it, a second after it was dropped, and
back after its respawn time if it has one), a weapon's one blow at a time, and a creature's
health. What taking a pickup means stays the game's (a weapon held, a spell learnt, mana
poured), so another game's pickups can use the same brain with a body of their own. The subset grows as a script needs it. A real times a real is refused for now,
because a host's real may be a plain integer; a fixed-point real type would allow it.

The native builds use Godot's axes, x, y up and z, and its yaws (`rotation.y`: 0 faces -z), so a
script's `v.y` or `Vector3.UP` means the same everywhere. The tools turn each BSP as they convert
it: its x, y, z become -x, z, y, as in goldsrc-godot, still in map units, 40 to the metre. hop's and
pmove's headers, which default to a BSP's z up, are built with `HOPBSP_UP=1` and `PMOVE_UP=1`.

The crossbow's bolt is the first with vectors (`scripts/brains/crossbow_brain.gd`): where it starts,
how fast it goes, whom it hurts and when it is gone are the script's; its body, `scripts/bolt.gd` in
Godot (a `RigidBody3D`) and `cast.h`'s `bolt` here, says what it met and who is about.

