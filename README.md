# Wanderyn

A small adventure game, ported to Godot 4 from a VR-chamber game built on the Toadlet engine. Walk
the island, take up a sword or crossbow, and follow three soldiers into the cathedral.

It is also the example project for four Godot libraries, each used the way its README shows:

| Library | What it does here | Where to look |
|---|---|---|
| [goldsrc-godot](https://github.com/alanfischer/goldsrc-godot) | Imports the `.bsp` maps (geometry, lightmaps, collision, entities) as scenes. A shader hook turns the maps' sunlight down with the time of day. | `assets/maps/*.bsp.import`, `scripts/level_loader.gd`, `shaders/goldsrc_hook.gdshaderinc` |
| [hop-godot](https://github.com/alanfischer/hop-godot) | The physics engine (`physics/3d/physics_engine="Hop Physics"`): BSP clip hulls, the terrain's heightmap, rigid-body items. | `project.godot`, `scripts/import/terrain_import.gd` |
| [pmove-godot](https://github.com/alanfischer/pmove-godot) | GoldSrc movement (stepping, sliding, friction, air control) for the player and the creatures. | `scripts/player.gd`, `scripts/creature.gd` |
| [overcast-godot](https://github.com/alanfischer/overcast-godot) | The sky, its day and night, clouds that shade the ground, and rain and snow that wet it and lie on it: the models and terrain through `OvercastMaterials`, the maps through the shader hook. | `scripts/sky.gd`, `scripts/weather.gd`, `shaders/goldsrc_hook.gdshaderinc` |

## Running it

```sh
git clone https://github.com/alanfischer/wanderyn.git
cd wanderyn
./setup.sh
```

`setup.sh` fetches the libraries. goldsrc-godot and hop-godot are native (GDExtension), so it
downloads their prebuilt binaries for the release each submodule is pinned at, or compiles them
with `./build.sh` (needs cmake and zig) when a submodule is not at a release. It then runs Godot's
first import. Open the project in Godot 4.7 and run it; `scenes/levels/island.tscn` is the main
scene.

WASD moves, Space jumps, Shift runs, the mouse looks, and left click uses what you hold; walk over
a weapon to take it. Escape frees the mouse. On the island, F5 cycles the weather (clear, rain,
a freeze that ices the wet ground over, snow, sleet) and F6 jumps to where it is heading.

On a touch screen (`scripts/touch_controls.gd`), the left thumb moves with a stick that appears
where it lands, a drag anywhere else looks, and buttons jump, use what you hold, toggle running and,
on the island, cycle the weather.

## In the browser

`.github/workflows/pages.yml` exports the game for the web on each push to `main` and serves it
from GitHub Pages (Settings, Pages, Source: GitHub Actions). The export is `web/build.sh`:
goldsrc-godot and hop-godot are GDExtensions, so it compiles them to WebAssembly side modules with
Emscripten 4.0.20 (the version Godot 4.7's web templates are built with), names them in their
`.gdextension` files, and exports with the web template for extensions, without threads, so the
page needs no special headers. The page (`web/shell.html`) fills the window; on a phone the first
touch takes the whole screen, and it asks to be turned on its side. The browser renders with
Godot's Compatibility renderer, so the volumetric fog of Forward+ is not there.

A phone or tablet draws less (`scripts/quality.gd`): the 3D at no more than 720 pixels high, scaled
up to the screen (`scripts/frame_budget.gd`), two shadow cascades over 50 m rather than four over
100, no glow, half the grass drawn to 60% of the distance, fires without shadows, and the terrain's
and models' coarser levels of detail sooner. Add
`?quality=low` or `?quality=high` to the page's address to choose either way, and `?fps` to see the
frame rate and the 3D's resolution in the corner.

The Compatibility renderer compiles a version of a shader the first time something is drawn with it,
and stops the game until it is done. `scripts/shader_warmup.gd` draws every shader of a level once as
it loads, in each light it can meet, and nothing in play turns on or off what a shader is compiled
for, the fog above all: the player's underwater fog changes its numbers, never `fog_enabled`.

That renderer lights in sRGB rather than linear, so some things are set for it apart:

- it adds a shadow-casting sun to the sky's light in sRGB, which comes out far too bright, so there
  `scripts/sky.gd` gives the sun only the share of its energy (`sun_share`) that makes the sum right;
- the film's curve (ACES) is for linear light and is left off, or it crushes the darks and blows out
  the pale walls;
- it has no auto exposure to open up at night, so there the moon and the night sky's light are
  brighter (`PLAIN_MOON_LIGHT`, `PLAIN_NIGHT_AMBIENT`), and the maps take less of the day's sun
  (`PLAIN_MAP_SUN`);
- it has no temporal smoothing, so on a computer it draws with 2x multisampling
  (`scripts/frame_budget.gd`), paid for by two shadow cascades rather than four.

Before the export, `web/build.sh` runs `tools/bake_level.gd`, which works out where rain stops on the
island and where its grass and stones lie, and saves both beside the scene, out of git: in the
browser that took half the loading. Anywhere else the level works them out as it starts.

To export it yourself, after `./setup.sh`, with Emscripten 4.0.20's `emcmake` on the path and the
Godot 4.7 web export templates installed: `web/build.sh`, then serve `build/web` over http.

## How it fits together

- **Levels** (`scenes/levels/`) are a `LevelLoader` node naming its map. The loader instances the
  imported map, then spawns a scene from `scenes/entities/` for each entity the map holds, by
  classname (`SPAWNS` in `scripts/level_loader.gd`), and puts the player at `info_player_start`.
  A spawn's root script reads the entity's keys in `setup(ent)`.
- **Maps** import through goldsrc-godot's importer. Each `.bsp.import` holds the options: the
  0.025 scale (inches to metres) and the shader hook.
- **The sky** (`scripts/sky.gd`) is an `OvercastSky` on the environment, turning with the time of
  day, with volumetric clouds and fog; it moves the sun and converts the level's StandardMaterial3Ds
  so clouds shade them. The maps are lit by their lightmaps and the rest by Godot, so to dim the maps
  as the terrain dims it lights a white patch Godot's way off screen and hands the map shaders its
  sky and sun light, as shares of noon's, in the `wanderyn_sky_light` and `wanderyn_sun_light`
  globals. The game opens at midnight, and every night has northern lights, which light the
  island through the sky's own light (not on phones); `time_of_day` in `scenes/levels/island.tscn`
  and the `aurora` settings in `sky.gd` change that.
- **The desktop's lighting** (`scripts/lighting.gd`, Forward+ only): global light (SDFGI) lights
  the terrain, the models and the fog from what is round them; on the island the maps take their
  sun from the sky's sun as the terrain does, not from their lightmaps, so their shadows turn with
  the day and the models cast theirs on them (`use_map_sun` in `scripts/sky.gd`, the live sun in
  `shaders/goldsrc_hook.gdshaderinc`); AgX and auto exposure act as an eye, which takes a few
  seconds to get used to the cathedral's dark (`scripts/interior.gd` gives it a haze that holds the
  firelight). The browser and phones draw as before. Run with `-- --classic-lighting` to compare.
- **The desktop's surfaces** (`scripts/surfaces.gd`, Forward+ only): each texture has a normal map
  and an occlusion, roughness and metallic map, made from the texture itself by
  `tools/make_materials.py` (in a photo of a wall the joints are in shadow, so darker reads as
  further in) and kept in `assets/materials/`. The models take them on their StandardMaterial3Ds;
  the maps through the shader hook, which goldsrc-godot gives tangents and a `goldsrc_material`
  call: the live sun and the fires light the relief, the lightmap's light leans across it toward
  where it brightens, the recesses darken, marble and steel shine, and rain smooths and fills it.
  Run with `-- --classic-materials` to compare; after changing a texture or its line in the tool,
  run `python3 tools/make_materials.py` (needs numpy and Pillow).
- **The desktop's map detail**, with the surfaces: at load `GoldSrcEdges.bevel` (goldsrc-godot)
  rounds the map's outside corners for real, about 10 cm, in the drawn meshes only (collision is
  the BSP's own, as before), and `GoldSrcEdges.annotate` gives each triangle its nearest corners,
  which the shader hook uses to shade into the inside ones, run rain streaks down from an outdoor
  wall's top and grime up its foot (where it meets a floor, or stands in the island's ground).
  Masonry and rock also take damp stains with a tide line, most indoors, and moss outdoors on tops
  and up from the ground. The map textures' ORM maps carry a height in alpha for parallax.
  `scripts/rubble.gd` lays chips and heaps of each masonry wall's own stone along its foot, and
  `scripts/trim.gd` caps the free-standing masonry walls with a coping of separate blocks and puts
  corner stones up their square outside corners; none of it collides. They take the map's baked
  light where they lie (`GoldSrcEdges.light`) and are lit as the map is, by day and night
  (`shaders/map_stone.gdshader`, on the maps' layer).
- **The ground**: the terrain's importer (`scripts/import/terrain_import.gd`) makes its 128x128
  heightmap four times finer, with its detail layer, in 64-cell tiles that each have levels of
  detail from Godot's simplifier; `scripts/ground_cover.gd` lays grass on the
  green of its colour map and stones on the pale and the steep, in chunks that draw only near the
  eye, and a few boulders (`shaders/rock.gdshader`), solid, kept off the ways the story's people
  walk. The grass (`shaders/grass.gdshader`) bends with the weather's wind and sinks under its snow.
  What is seen up close is `shaders/terrain.gdshader`, which `scripts/terrain_look.gd` puts on it:
  turf, soil, rock and shingle textures, laid where the colour map is green, brown or pale and round
  the sea. `scripts/water.gd` shows the same shingle through the shallows, with foam at the edge.
- **The shore**: the player can't enter the water. `scripts/shore.gd` stands an unseen wall along the
  waterline as the island starts, from the terrain's heightmap, on a collision layer that only the
  player and the items meet. The native builds have no such wall.
- **The island's shape**: `tools/reshape_terrain.py` made the heightmap
  (`assets/terrain/terrainForMap.bmp`) from the original game's: no slope over 32 degrees, and dry
  land from the outpost to the cathedral, with the ground under the buildings and the cellar's pit
  left where the maps need it. Change its numbers and run it again to reshape the island.
- **The story**'s steps, from Bob greeting the player to the portal after the golem, and what moves
  it on (who is near whom, who has finished speaking, the golem), are `scripts/story/story.gd`.
  It is written in a small subset of GDScript, so the native builds (the GBA and the fx-CG50,
  which share one game: [native](native/README.md)) can run it too, as the C++ that
  `native/tools/gdsub.py` makes of it ([gdsub](native/README.md#gdsub-gdscript-for-the-native-builds)).
  Its host, `scripts/story/story_host.gd`, is what it can see and do; `scripts/story_manager.gd`,
  an autoload, tells the host what it sees each tenth of a second and carries out what the story
  says: it walks the soldiers between story points, plays their lines and the music, and shows the
  title, controls and credits screens. Edit `story.gd` and run `native/tests/run.sh`, which
  remakes nothing but checks that the C++ is up to date and that both say the same.

## Assets

The models, sprites, sounds and maps in `assets/` were converted once from the original game's data
by the scripts in `tools/` (`convert_all.py` runs them all). The original data is not in this
repository; the converted assets are, so nothing in `tools/` is needed to run the game.

The ground's close-up textures (`assets/terrain/ground_albedo.webp` and `ground_normal.png`) are not the
original game's: `tools/ground_textures.py` packed them from Forrest Ground 01, Forest Ground 04, Mossy
Rock and Coast Sand 03 by [Poly Haven](https://polyhaven.com), all CC0.

`tools/bake_light.py` (needs numpy) adds a light to a compiled map without its compiler: its entities,
and its light on the walls, shadows and all, as a lightmap layer of its own that night does not dim.
The candle in the shed with the sword was made with it.
