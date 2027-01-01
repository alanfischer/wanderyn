# Wanderyn

A small adventure game, ported to Godot 4 from a VR-chamber game built on the Toadlet engine. Walk
the island, take up a sword or crossbow, and follow three soldiers into the cathedral.

It is also the example project for four Godot libraries, each used the way its README shows:

| Library | What it does here | Where to look |
|---|---|---|
| [goldsrc-godot](https://github.com/alanfischer/goldsrc-godot) | Imports the `.bsp` maps (geometry, lightmaps, collision, entities) as scenes. A shader hook turns the maps' sunlight down with the time of day. | `assets/maps/*.bsp.import`, `scripts/level_loader.gd`, `shaders/goldsrc_hook.gdshaderinc` |
| [hop-godot](https://github.com/alanfischer/hop-godot) | The physics engine (`physics/3d/physics_engine="Hop Physics"`): BSP clip hulls, the terrain's heightmap, rigid-body items. | `project.godot`, `scripts/import/terrain_import.gd` |
| [pmove-godot](https://github.com/alanfischer/pmove-godot) | GoldSrc movement (stepping, sliding, friction, air control) for the player and the creatures. | `scripts/player.gd`, lite-godot's `addons/lite/actor.gd` |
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

The title offers the classic version too: the same game with the original's soldiers, darklings, golem, frogs and lifeboat, and the golem's rock.
Left and right, or the mouse, choose, and what goes on from the title starts the one that is lit.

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
100, no glow, half the grass drawn to 60% of the distance, fires without shadows and drawn in fewer
steps, and the terrain's and models' coarser levels of detail sooner. Add
`?quality=low` or `?quality=high` to the page's address to choose either way, and `?fps` to see the
frame rate and the 3D's resolution in the corner.

The Compatibility renderer compiles a version of a shader the first time something is drawn with it,
and stops the game until it is done. `scripts/shader_warmup.gd` draws every shader of a level once as
it loads, in each light it can meet, and nothing in play turns on or off what a shader is compiled
for, the fog above all: the player's underwater fog changes its numbers, never `fog_enabled`.

It also waits for each shader before it asks for the next, which took most of a minute on a first visit. So
after the export `web/capture_shaders.py` plays it in a headless Chrome and lists every shader it asked for
(`shaders-high.json`, `shaders-low.json`), and the page has the browser compile them all at once while the
game downloads. Browsers of Chrome's family only, and only on a visit since which something has changed.

The sky's light on the scene follows the sky a step a frame there (`Sky.PROCESS_MODE_INCREMENTAL`, set in
`scripts/sky.gd`), rather than being drawn whole in every frame.

That renderer lights in sRGB rather than linear, so some things are set for it apart:

- it adds a shadow-casting sun to the sky's light in sRGB, which comes out far too bright, so there
  `scripts/sky.gd` gives the sun only the share of its energy (`sun_share`) that makes the sum right;
- the film's curve (ACES) is for linear light and is left off, or it crushes the darks and blows out
  the pale walls;
- it has no auto exposure to open up at night, so there the moon and the night sky's light are
  brighter (`PLAIN_MOON_LIGHT`, `PLAIN_NIGHT_AMBIENT`), and the maps take less of the day's sun
  (`PLAIN_MAP_SUN`);
- it has no temporal smoothing, so on a computer it draws with 2x multisampling
  (`scripts/frame_budget.gd`), paid for by two shadow cascades rather than four;
- it takes no softness from the sun's size, so there `scripts/sky.gd` asks for the 13-sample shadow
  filter and blends the cascades, on phones too, or the shadows' edges come out in steps;
- it has no decals, so the charring under the big fires (`scripts/scorch.gd`) is a copy of the level's
  own triangles there, drawn over them.

Before the export, `web/build.sh` runs `tools/bake_level.gd`, which works out where rain stops on the
island and where its grass and stones lie, and saves both beside the scene, out of git: in the
browser that took half the loading. Anywhere else the level works them out as it starts.

To export it yourself, after `./setup.sh`, with Emscripten 4.0.20's `emcmake` on the path and the
Godot 4.7 web export templates installed, and Chrome for the list of shaders: `web/build.sh`, then serve `build/web` over http.

## On a Meta Quest

`./deploy_quest.sh` builds the game for a Quest 2, 3, 3S or Pro, installs it on the one plugged in over USB (developer
mode on) and starts it. It compiles goldsrc-godot and hop-godot for Android and fetches
[Godot OpenXR Vendors](https://github.com/GodotVR/godot_openxr_vendors); its first lines say what it needs.

What you hold is in your right hand. The oar and the sword hurt whoever their blade meets when you swing them, and do
nothing when you don't; the crossbow shoots where you point it, with the trigger. The left stick walks the way you look
and runs once pressed in, the right stick turns, and A jumps. A step in the room is a step in the game. There is
no weather button there: rain's haze hid the whole view on a Quest 3S, and took the frame rate down to 7.

- `scripts/vr.gd` (the `VR` autoload) knows whether there is a headset. With none, nothing below is there.
- `scripts/vr_rig.gd` is the player's head and hands, which `player.gd` makes and asks for what the keys give elsewhere.
- `scripts/vr_swing.gd` puts a weapon in the hand (`HOLDS`: how big, and where it is gripped) and tells a swing from a
  hand that only moves.
- `scripts/vr_screen.gd` hangs the title, credits and captions before the player on a panel.

It draws as the browser does on a phone (the Compatibility renderer, `Quality.low()`), for each eye.
`godot --headless --fixed-fps 60 --path . -s res://tools/test_vr.gd` plays the start of it with a made-up head and hands,
on a computer without a headset.

## How it fits together

- **Levels** (`scenes/levels/`) are a `LevelLoader` node naming its map. The loader instances the
  imported map, then spawns a scene from `scenes/entities/` for each entity the map holds, by
  classname (`SPAWNS` in `scripts/level_loader.gd`), and puts the player at `info_player_start`.
  A spawn's root script reads the entity's keys in `setup(ent)`.
- **Maps** import through goldsrc-godot's importer. Each `.bsp.import` holds the options: the
  0.025 scale (inches to metres) and, for the island, the shader hook.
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
  `shaders/goldsrc_hook.gdshaderinc`); AgX and auto exposure act as an eye, which opens less by night, so the
  night stays dark (`NIGHT_EXPOSURE_SCALE`), and takes a few
  seconds to get used to the cathedral's dark (`scripts/interior.gd` gives it a haze that holds the
  firelight). The browser and phones draw as before. Run with `-- --classic-lighting` to compare.
- **The ground**: the terrain's importer (`scripts/import/terrain_import.gd`) makes its 128x128
  heightmap four times finer, its one hole (the cellar's) cut close inside the walls that hide it,
  with its detail layer, in 64-cell tiles that each have levels of
  detail from Godot's simplifier; `scripts/ground_cover.gd` lays grass on the
  green of its colour map and stones on the pale and the steep, in chunks that draw only near the
  eye, and a few boulders (`shaders/rock.gdshader`), solid, kept off the ways the story's people
  walk; heather in drifts and driftwood along the beach. `scripts/trail.gd` is the path worn from the
  huts to the outpost and the cathedral: its points, and where it lies for the ground to draw and the
  plants to keep off. The grass (`shaders/grass.gdshader`) bends with the weather's wind and sinks under its snow.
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
- **Feet and mouths**: `scripts/foot_ik.gd` stands the soldiers' and darklings' feet on the ground under each of
  them, bending their knees, as their animations were made for a flat floor, and lays the frogs along it, body and all
  (`godot --headless --fixed-fps 60 --path . -s res://tools/test_ground.gd` tries them on the island's hills, and the
  ground before the cellar's door). `scripts/mouth.gd` shapes a soldier's
  mouth to the words of his line, from `assets/voices/mouths.json`, which `tools/mouths.py` makes from the recordings
  and the captions (it needs ffmpeg, and `pip install pocketsphinx numpy`). Run it again after a line changes.
- **Soldiers go as fast as their feet**: `WALK_SPEED` and `RUN_SPEED` in `scripts/soldier.gd` are the speeds of their
  walk and run animations (`godot --headless --path . -s res://tools/test_soldier_stride.gd` measures them).
- **Dead darklings and soldiers** fall loose: `scripts/ragdoll.gd` makes jointed boxes of a body, measured from its model, that
  tumble with the blow and come to rest on whatever is under them. How far each joint
  turns is there too, and which bones they are is `PARTS` in `scripts/darkling_look.gd` and `scripts/soldier_look.gd`
  (`godot --headless --fixed-fps 60 --path . -s res://tools/test_ragdoll.gd` lets one of each fall).
  A soldier's sword falls from his hand.
- **The story**'s steps, from Bob greeting the player to the portal after the golem, and what moves
  it on (who is near whom, who has finished speaking, the golem), are `scripts/story/story.gd`.
  It is written in a small subset of GDScript, so the native builds (the GBA and the fx-CG50,
  which share one game: [native](native/README.md)) can run it too, as the C++ that
  `extern/lite-godot/tools/gdsub.py` makes of it ([gdsub](https://github.com/alanfischer/lite-godot#gdsub-gdscript-as-c)).
  Its host, `scripts/story/story_host.gd`, is what it can see and do; `scripts/story_manager.gd`,
  an autoload, tells the host what it sees each tenth of a second and carries out what the story
  says: it walks the soldiers between story points, plays their lines and the music, and shows the
  title, controls and credits screens. Edit `story.gd` and run `native/tests/run.sh`, which
  remakes nothing but checks that the C++ is up to date and that both say the same.

## Assets

The models, sprites, sounds and maps in `assets/` were converted once from the original game's data
by the scripts in `tools/` (`convert_all.py` runs them all). The original data is not in this
repository; the converted assets are, so nothing in `tools/` is needed to run the game.

The darkling, the frog, the golem, the soldiers, the lifeboat and the rock the golem throws are not the original game's: `tools/model_art.py`
sculpts them as solids (`tools/sculpt.py`), has Blender cut those down to about 2,400, 1,300, 1,200, 3,700, 600 and 360
triangles, and bakes the detail into their colour, normal, roughness, metal and glow maps (about two minutes for the
largest; `DRAFT=1 OUT=folder` for a quick look). The bones and animations are the original's (`--check` compares them); the
soldiers have a blend shape too, `blink`, which `scripts/blink.gd` shuts their lids with (`tools/test_soldier_eyes.gd`
tries it). `tools/test_models.py` looks for holes in the lifeboat and for slivers in the soldiers' faces.
The original's own are in `assets/models/classic`, for the classic version: `scripts/classic.gd` puts their meshes on
the same bones, and `scripts/title_choice.gd` is the choice on the title
(`godot --headless --fixed-fps 60 --path . -s res://tools/test_classic.gd` plays the start each way). The browser's export
leaves them out, and the choice with them, and the native builds have neither.
`convert_all.py` would write the original models over them. After a change, render their sprites for the GBA and the
calculator again (`native/tools/render_sprites.gd`); the frog has no sprites there, and the rock is drawn as spots (`native/wanderyn/cast.h`).

The ground's close-up textures (`assets/terrain/ground_albedo.webp` and `ground_normal.png`) are not the
original game's: `tools/ground_textures.py` packed them from Forrest Ground 01, Forest Ground 04, Mossy
Rock and Coast Sand 03 by [Poly Haven](https://polyhaven.com), all CC0.

The sharper map textures (`assets/textures_hd/`, swapped in by `scripts/hd_textures.gd` on the
desktop, and their half-size copies in `assets/textures_web/`, which the browser fetches as a pack
of their own once the game runs) are made by `tools/hd_textures.py` from the maps' own
`textures.wad`. Phones and tablets keep the originals. The most-seen stone, floor and planks take their fine detail from Stone Wall 04,
Broken Wall, Dirty Concrete, Planks Brown 10 and Weathered Brown Planks by
[Poly Haven](https://polyhaven.com), all CC0, under the original's colour and stains; the rest are
the originals upscaled four times by [Real-ESRGAN](https://github.com/xinntao/Real-ESRGAN).

`tools/bake_light.py` (needs numpy) adds a light to a compiled map without its compiler: its entities,
and its light on the walls, shadows and all, as a lightmap layer of its own that night does not dim.
The candle in the shed with the sword was made with it.
