# native: the game the GBA and fx-CG50 builds share

Wanderyn on small machines, on the engine in [../extern/lite-godot](https://github.com/alanfischer/lite-godot):
the frame loop, the renderer, the walk, bodies moved by pmove, shots, sprites, the HUD, and the tools
that convert maps and turn GDScript into C++ (gdsub). Its README says what the engine asks of a game.

What is here is this game on it (`wanderyn/`): the island and the cathedral, the cast, the credits, and
the C++ gdsub makes of the GDScript the Godot game runs.

The GBA build ([../gba](../gba/README.md)) and the fx-CG50 port ([../cg50](../cg50/README.md)) each
run this same game; neither includes the other's files. The machine is reached only through the
engine's `platform.h`, which each build fills in:

| Asks the platform for | fx-CG50 (`cg50/src/cg50.cpp`, on `platform_gint.cpp` or the simulator) | GBA (lite-godot's `gba/platform_gba.cpp`) |
|---|---|---|
| the frame the renderer draws into, and showing it (`frame`, `present`) | an array in RAM, scaled up onto the 396 × 224 RGB565 screen | mode 4's hidden page, flipped at the vertical blank |
| the map's palette (`set_palette`) | an RGB565 table for the scaling | the GBA's palette registers |
| the views (`num_views`, `view_of`, `show_view`) | BIG, GBA, FAST | HALF (rows shown twice), BAR, FULL |
| the sprites (`sprites_ahead` before the render, `frame_drawn` after it) | drawn in software at the screen's resolution over the scaled-up frame, behind what is nearer (its depth) | drawn in software into the frame before the HUD, through masks of what the renderer's walk left open when it reached each sprite's leaf, matched to the map's palette (lite-godot's `gba/sprites_gba.h`) |
| the player's actions (`actions`) and the key help (`help`) | a key each | the D-pad, A, B, L, R, Start, and Select chords |
| the clock (`ticks`, `ticks_to_us`) | a TMU through gint | timers 2 and 3, counting CPU cycles |
| fast RAM for a map's textures (`texture_ram`) | none: the caches serve them in place | 80 KB of EWRAM |
| the resource pack (`resource_index`, `load_resource`, `free_ram`) | `Wanderyn.res` beside the add-in, read into RAM | in the cartridge, read in place |

What only a machine has is apart from the rest: start-up, the screen, keys, clock, fast loops and
where its memory goes. The GBA's is lite-godot's `gba/`, which Wizard Wars uses too; the fx-CG50's is in
`cg50/`. A change here, or in lite-godot, reaches both builds. `gba/Makefile` and `cg50/Makefile`
(and through it `cg50/CMakeLists.txt`) compile it.

| Path | What | Used by |
|---|---|---|
| `wanderyn/game.cpp`, `game.h` | the game: the island and the cathedral and the way between them, the story told and its cast, the credits | both |
| `wanderyn/player_config.h` | how fast the player walks, runs, jumps and falls, in pmove's terms, from `player_speeds_gen.h`: made by gdsub from `scripts/player_speeds.gd`, which Godot's `player.gd` reads | the walk |
| `wanderyn/story_gen.h` | the story's steps and what moves it on, made by gdsub from `scripts/story/story.gd` (which Godot runs itself): edit that, not this | the game |
| `wanderyn/story.h` | the story's host (`scripts/story/story_host.gd`'s twin): what the story sees (the player, the soldiers, the story points, the golem) and the commands it gives (who speaks, who walks where, when the cathedral loads) | the game |
| `wanderyn/soldier_gen.h`, `darkling_gen.h`, `golem_gen.h` | the creatures, whole: what any creature does (`scripts/creature.gd`: its health, blows, touches, death) and what a soldier, a darkling and the golem do on top of it, made by gdsub from `scripts/soldier.gd`, `darkling.gd` and `golem.gd` (which Godot runs themselves): edit those, not these. Each is a class over lite-godot's actor (`src/actor.h`, Godot's `addons/lite/actor.gd`) | the cast |
| `wanderyn/weapon_gen.h`, `bolt_gen.h` | a weapon, whole (how near it is picked up from, its harm, its reach, how long a use lasts, whom a swing hits, how it is thrown down), and a crossbow's bolt, made by gdsub from `scripts/weapon.gd` and `bolt.gd` (which Godot runs themselves): edit those, not these. Each is a class over lite-godot's thing (`src/thing.h`, Godot's `addons/lite/thing.gd`) | the cast |
| `wanderyn/falling.h` | what physics moves of the props, as Godot moves its `RigidBody3D`s: the lifeboat and the weapons fall, are thrown and come to rest, on hop::lite against the level | the cast |
| `wanderyn/cast.h` | a map's things on a native build: the story's soldiers (where the map puts them, the story's commands handed on, what the story sees of them), who there is for them, its darklings and its golem to see and how they look, its props and its fires, the player's oar, sword or crossbow, with its bolts and the golem's rocks, and the sprites and spots they show as | the game |
| `tests/run.sh` | checks every `*_gen.h` is up to date, runs lite-godot's own tests, and plays the story's scenarios (`tests/story/`) and random ones through its C++ in float and Q16 and, with Godot, through `story.gd`, and the creatures (`tests/creatures/`) and the weapons and bolts (`tests/things/`), over a stand-in actor and thing, through their C++ and GDScript: all must say the same | |
| `tools/gen.sh` | makes every `*_gen.h` again after a shared script is edited; `--check` says whether they are up to date | |
| `tools/render_sprites.gd` | renders the sprite sheets (`assets/sprites/Soldier/`, `Darkling/`, `Golem/`, `Props/`, `Fire/`) from the game's scenes in Godot: run it again when a model changes, or add a scene to it for more | |
| `wanderyn/check_places.h` | where the checks' scripts put the camera, and the frames they save | `gba/`'s `make check`, the calculator's simulator |
| `wanderyn/maps.mk` | the maps' sources, the island's sky, fog and convert options, the sprite sheets, and where the engine is | `gba/Makefile`, `cg50/Makefile` |
| `wanderyn/kind.h` | what a map's entity is to the game, by its classname | the cast |
| `wanderyn/anims.h` | the animations its sprite sheets can have, in `maps.mk`'s order | the cast |
| `tools/lines.py` | the soldiers' lines and the golem's roar, from `scripts/story/lines.gd`, as `wanderyn/lines_gen.h` | the cast |

The details of each piece are in the GBA build's notes, where they were worked out: the renderer
in [../gba/RENDERER.md](../gba/RENDERER.md), the ground in [../gba/ISLAND.md](../gba/ISLAND.md),
the traces in [../gba/TRACE.md](../gba/TRACE.md) and [../gba/PHYSICS.md](../gba/PHYSICS.md), the
walk in [../gba/WALK.md](../gba/WALK.md). They were written with benchmark ROMs that have since
been removed for the game ROM; their numbers stand as measured then.

## The scripts it shares with Godot

[gdsub](https://github.com/alanfischer/lite-godot#gdsub-gdscript-as-c) turns these into C++, and Godot
runs them as they are. After editing one, make its C++ again:

```sh
native/tools/gen.sh
```

- **The story** (`scripts/story/story.gd`). Its host is written twice, `scripts/story/story_host.gd` and
  `wanderyn/story.h`, which makes its floats whole millimetres.
- **The creatures** (`scripts/creature.gd`, and `soldier.gd`, `darkling.gd` and `golem.gd`, which extend it): every rule, speed,
  distance and move. They stand on lite-godot's actor, which is how a script sees and moves someone in the world:
  `addons/lite/actor.gd` in Godot, a `PmoveCharacter3D`, and `src/actor.h` here, over the same pmove. What a script
  leaves `@abstract` is what differs: in Godot `soldier_look.gd`, `darkling_look.gd` and `golem_look.gd` (skins, voices and sounds, a soldier's head and eyes, the meteor, the
  rock's scene), here the small hosts in `cast.h` (which sprite, how long an animation lasts, who there is).
  A soldier here has no head to turn, so he turns whole to whoever he is told to face.
- **The weapons and the bolts** (`scripts/weapon.gd`, `bolt.gd`): every rule and number of the oar, the sword and the crossbow,
  so a weapon is changed in one place. They stand on lite-godot's thing, a `RigidBody3D` in Godot (`addons/lite/thing.gd`,
  and `src/thing.h` here). Their looks and sounds in Godot are `weapon_look.gd`'s and `bolt_look.gd`'s; here `cast.h` has their hosts.
  Physics is each build's own: Godot's, and `falling.h` and lite-godot's `shots.h` here.
- **The player's speeds** (`scripts/player_speeds.gd`): constants alone, with no host.

`tests/run.sh` plays the same scenarios through both: the hand-written ones in `tests/story/`,
`tests/creatures/` and `tests/things/`, and a few hundred random ones, on a grid where float, double and Q16
distances are all exact, so the builds agree even on a tie. A creature's velocities are held only to 2 cm a second,
since the C++ counts in whole millimetres.
