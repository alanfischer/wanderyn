extends SceneTree
## The sprite sheets for the native builds, rendered from the game's own scenes: the soldiers
## (scenes/entities/soldier.tscn, with their skins, swords and animations) and the props the maps
## place (torches, candles, the book, the weapons, the lifeboat, the portal). Run from the
## project's folder, with a display (xvfb-run on a server):
##
##     godot --rendering-driver opengl3 --path . -s native/tools/render_sprites.gd
##
## It writes assets/sprites/<Folder>/<name>.png and a .json beside it for each entry in SHEETS: 8
## rows, one for each direction the thing is seen from (row k: from k * 45 degrees counterclockwise
## of its local +Z, seen from above), and a column for each frame of its animations, in order. A
## cell is square, about DENSITY metres a pixel (the calculator's screen pixels at talking distance;
## a sheet's "density" overrides it),
## and big enough for the thing seen from any side; its origin is on the cell's middle column,
## `below` rows above the bottom. The .json gives the cell's span (metres), `below` and the
## animations' columns and ms a column. extern/lite-godot/tools/sprites.py turns each sheet into sprite data.

const DENSITY := 2.2 / 80.0 # every sheet, the darklings' too, has to fit the calculator's RAM
const SS := 4 # rendered SS times finer each way, then averaged down
const MAX_CELL := 240 # rows a column of sprite data can address
const HELD_CELL := 112 # a held weapon's cell: the view's height, in about half the calculator's pixels
const HELD_FOV := 75.0 # scenes/player.tscn's camera, top to bottom
const HELD_ASPECT := 360.0 / 222.0 # the calculator's view, across to down
const FALL_BACK := 0.6 # metres a soldier's fall (die) is drawn back along his +Z, to fit his cell

## name, folder, scene, the entity keys its setup() takes (and properties set after), and its
## animations: a name, the
## animation each plays (by the sheet's name, "" for the rest), frames taken evenly over it, and
## ms a frame shows, and true if it plays once (its frames then run to its end). A prop with no
## animations is one still frame. Soldiers keep a fixed span, so
## that the three are the same size. A soldier falls (die) as creature.gd's die() plays it, forward
## along his +Z, further than the cell reaches: its frames are rendered FALL_BACK metres back along it,
## which the native builds give back when they draw them (native/wanderyn/cast.h's soldier_fall_forward).
const SHEETS := [
	{ "name": "Bob", "folder": "Soldier", "scene": "res://scenes/entities/soldier.tscn",
		"ent": { "targetname": "Bob", "body": "0" }, "span": 2.2, "anims": [
			["idle", { "Bob": "idle1", "": "swordHoldStand" }, 1, 1000],
			["run", { "": "run" }, 4, 180],
			["talk", { "": "talk" }, 2, 375],
			["die", { "": "dieForward" }, 2, 362, true]] },
	{ "name": "Jeff", "folder": "Soldier", "scene": "res://scenes/entities/soldier.tscn",
		"ent": { "targetname": "Jeff", "body": "2" }, "span": 2.2, "anims": [
			["idle", { "Bob": "idle1", "": "swordHoldStand" }, 1, 1000],
			["run", { "": "run" }, 4, 180],
			["talk", { "": "talk" }, 2, 375],
			["die", { "": "dieForward" }, 2, 362, true]] },
	{ "name": "Fred", "folder": "Soldier", "scene": "res://scenes/entities/soldier.tscn",
		"ent": { "targetname": "Fred", "body": "1" }, "span": 2.2, "anims": [
			["idle", { "Bob": "idle1", "": "swordHoldStand" }, 1, 1000],
			["run", { "": "run" }, 4, 180],
			["talk", { "": "talk" }, 2, 375],
			["die", { "": "dieForward" }, 2, 362, true]] },
	# A darkling as the island's are (body 1). Its strike, leap, getting up and fall play once, so
	# their frames run to their ends.
	{ "name": "Darkling", "folder": "Darkling", "scene": "res://scenes/entities/darkling.tscn",
		"ent": { "body": "1" }, "set": { "spawn_as_meteor": false }, "anims": [
			["idle", { "": "idle" }, 1, 1000],
			["run", { "": "walk" }, 4, 242],
			["roll", { "": "roll" }, 2, 290],
			["stand", { "": "rollToStand" }, 3, 193, true],
			["attack", { "": "attack1" }, 3, 242, true],
			["leap", { "": "attack2" }, 3, 322, true],
			["die", { "": "dieForward" }, 3, 322, true]] },
	# The golem, the cathedral's: its roar, throw and fall play once. It is coarser than the rest
	# (big as it is, it still shows fine), and fewer frames, so that it fits in RAM with the
	# cathedral's props.
	{ "name": "Golem", "folder": "Golem", "scene": "res://scenes/entities/golem.tscn",
		"density": 2.2 / 44.0, "anims": [
			["idle", { "": "stand" }, 1, 1000],
			["run", { "": "walk" }, 4, 242],
			["roar", { "": "roar" }, 3, 967, true],
			["attack", { "": "throw" }, 3, 322, true],
			["die", { "": "die" }, 2, 484, true]] },
	{ "name": "Torch", "folder": "Props", "scene": "res://scenes/entities/torch.tscn", "hide": ["Flame"] },
	{ "name": "Talltorch", "folder": "Props", "scene": "res://scenes/entities/talltorch.tscn" },
	{ "name": "Candle", "folder": "Props", "scene": "res://scenes/entities/candle.tscn" },
	{ "name": "Book", "folder": "Props", "scene": "res://scenes/entities/book.tscn" },
	# The weapons lie flat on the ground: seen from level they are a sliver (the sword's under half
	# a pixel thick, so nothing of it was drawn), so they are seen from above, about as the player
	# looks down at one lying a few metres off. The sword's blade is thinner than a pixel even so:
	# "bold" draws every pixel it touches, edged in dark (_bolden): every weapon is, so that each
	# reads against the ground and the walls as the sword must.
	{ "name": "Sword", "folder": "Props", "scene": "res://scenes/entities/sword.tscn", "above": 40.0,
		"bold": true },
	{ "name": "Oar", "folder": "Props", "scene": "res://scenes/entities/oar.tscn", "above": 35.0, "bold": true },
	{ "name": "Crossbow", "folder": "Props", "scene": "res://scenes/entities/crossbow.tscn", "above": 30.0,
		"bold": true },
	# The weapons in the player's hand, as the player sees them (player.gd's pickup_item and
	# weapon_look.gd's taken): from its camera, held and then swung or fired. A cell is the right
	# end of the view, as tall as the view and as wide: the native builds draw it there, over
	# everything but the HUD's text.
	{ "name": "Heldsword", "folder": "Props", "scene": "res://scenes/entities/sword.tscn", "held": true,
		"bold": true, "anims": [
			["idle", { "": "hold" }, 1, 1000],
			["attack", { "": "attack" }, 5, 0, true]] },
	{ "name": "Heldoar", "folder": "Props", "scene": "res://scenes/entities/oar.tscn", "held": true,
		"bold": true, "reach": 1.62, "anims": [
			["idle", { "": "hold" }, 1, 1000],
			["attack", { "": "attack" }, 5, 0, true]] },
	{ "name": "Heldbow", "folder": "Props", "scene": "res://scenes/entities/crossbow.tscn", "held": true,
		"bold": true, "anims": [
			["idle", { "": "" }, 1, 1000],
			["attack", { "": "fire" }, 4, 0, true]] },
	{ "name": "Lifeboat", "folder": "Props", "scene": "res://scenes/entities/lifeboat.tscn" },
	{ "name": "Portal", "folder": "Props", "scene": "res://scenes/entities/portal.tscn" },
	# The fires, by wanderyn_effect type: 0 a wall torch's (the torch carries it), 1 a tall
	# torch's, 2 a campfire.
	{ "name": "Torchfire", "folder": "Fire", "fire": 0 },
	{ "name": "Tallfire", "folder": "Fire", "fire": 1 },
	{ "name": "Campfire", "folder": "Fire", "fire": 2 },
	# The portal's swirl (wanderyn_effect type 3, scenes/entities/portal_sprite.tscn): its frames,
	# seen from the front, its middle the origin. Coarser than the rest, near its pictures' own.
	{ "name": "Swirl", "folder": "Fire", "swirl": true, "density": 3.0375 / 80.0 },
]

var viewport: SubViewport
var camera: Camera3D


func _initialize() -> void:
	viewport = SubViewport.new()
	viewport.transparent_bg = true
	viewport.own_world_3d = true
	viewport.render_target_update_mode = SubViewport.UPDATE_ALWAYS
	root.add_child(viewport)
	var env := WorldEnvironment.new()
	env.environment = Environment.new()
	env.environment.background_mode = Environment.BG_CLEAR_COLOR
	env.environment.ambient_light_source = Environment.AMBIENT_SOURCE_COLOR
	env.environment.ambient_light_color = Color(1, 1, 1)
	env.environment.ambient_light_energy = 0.55
	viewport.add_child(env)
	camera = Camera3D.new()
	camera.projection = Camera3D.PROJECTION_ORTHOGONAL
	viewport.add_child(camera)
	var light := DirectionalLight3D.new()
	light.light_energy = 0.8
	camera.add_child(light)
	light.rotation_degrees = Vector3(-35, 30, 0) # from over the viewer's shoulder
	_render_all.call_deferred()


func _render_all() -> void:
	var only := OS.get_environment("SPRITES") # a comma-separated list of names, or all
	for s in SHEETS:
		if not only.is_empty() and not (s["name"] in only.split(",")):
			continue
		var made: Array = await _render(s)
		var base := "res://assets/sprites/%s/%s" % [s["folder"], s["name"].to_lower()]
		DirAccess.make_dir_recursive_absolute(ProjectSettings.globalize_path(base.get_base_dir()))
		made[0].save_png(ProjectSettings.globalize_path(base + ".png"))
		var f := FileAccess.open(ProjectSettings.globalize_path(base + ".json"), FileAccess.WRITE)
		f.store_string(JSON.stringify(made[1], "\t") + "\n")
		print("wrote ", base, ".png ", made[0].get_size())
	quit()


## Every mesh's box, in the thing's own space: its parts as they stand now.
func _bounds(node: Node3D) -> AABB:
	var box := AABB()
	var first := true
	for mi in node.find_children("*", "MeshInstance3D", true, false):
		if not (mi as MeshInstance3D).is_visible_in_tree() or mi.mesh == null:
			continue
		var b: AABB = node.global_transform.affine_inverse() * mi.global_transform * mi.get_aabb()
		box = b if first else box.merge(b)
		first = false
	return box


func _render(s: Dictionary) -> Array:
	if s.has("fire"):
		return await _render_fire(s)
	if s.has("swirl"):
		return await _render_swirl(s)
	var thing: Node3D = (load(s["scene"]) as PackedScene).instantiate()
	if s.has("ent") and thing.has_method("setup"):
		thing.setup(s["ent"])
	for key in s.get("set", {}): # standing in view (a darkling would wait unseen)
		thing.set(key, s["set"][key])
	if thing is RigidBody3D:
		thing.freeze = true
	viewport.add_child(thing)
	await process_frame
	await process_frame
	thing.set_physics_process(false)
	thing.set_process(false)
	# No sky here for metal to show, which would leave it dark: it is drawn more in its own colour.
	for mi: MeshInstance3D in thing.find_children("*", "MeshInstance3D", true, false):
		for surface in mi.get_surface_override_material_count():
			var mat := mi.get_active_material(surface) as BaseMaterial3D
			if mat != null:
				mat.metallic *= 0.5
	for hidden in s.get("hide", []): # drawn as sprites of their own
		thing.get_node(hidden).visible = false
	var anims: Array = s.get("anims", [["idle", {}, 1, 1000]])
	var player: AnimationPlayer = thing.get("animation_player") if "animation_player" in thing else null
	var held: bool = s.get("held", false)
	var dirs := 1 if held else 8

	var cell: int
	var span := 0.0
	var below := 0
	var up := Vector3.UP # the camera's up, for a sheet seen from above
	var centre := 0.0 # how far up the cell's middle is from the origin, along up
	if held:
		# player.gd's pickup_item and weapon_look.gd's taken, from its camera (player.tscn's fov):
		# the cell is the square at the right end of a view HELD_ASPECT wide to 1 tall.
		thing.position = Weapon.HELD_AT
		thing.rotation = Vector3(0, PI, 0)
		thing.scale *= thing.get("equipped_scale") if "equipped_scale" in thing else 1.0
		# A weapon that swings further left (the oar) has a bigger square, `reach` times the
		# view's height, still at the view's bottom right; its top is above the view's.
		var reach: float = s.get("reach", 1.0)
		cell = roundi(HELD_CELL * reach)
		camera.projection = Camera3D.PROJECTION_FRUSTUM
		camera.near = 0.05
		var h := 2.0 * camera.near * tan(deg_to_rad(HELD_FOV / 2.0))
		camera.size = h * reach
		camera.frustum_offset = Vector2(h * (HELD_ASPECT - reach) / 2.0, h * (reach - 1.0) / 2.0)
		camera.transform = Transform3D.IDENTITY
	else:
		# The cell: wide enough for the thing turned any way, tall enough for all of it, as the
		# camera sees it from level, or from `above` degrees over it.
		camera.projection = Camera3D.PROJECTION_ORTHOGONAL
		var box := _bounds(thing)
		var tilt := deg_to_rad(s.get("above", 0.0))
		var reach := 0.0
		var lo := 0.0
		var hi := 0.0
		for d in dirs:
			var angle := deg_to_rad(45.0 * d)
			var right := Vector3(cos(angle), 0, -sin(angle))
			var cam_up := Vector3(-sin(angle) * sin(tilt), cos(tilt), -cos(angle) * sin(tilt))
			for c in 8:
				var corner := box.get_endpoint(c)
				reach = maxf(reach, absf(corner.dot(right)))
				lo = minf(lo, corner.dot(cam_up))
				hi = maxf(hi, corner.dot(cam_up))
		span = s.get("span", maxf(2.0 * reach, hi - lo) * 1.04)
		cell = mini(MAX_CELL, ceili(span / s.get("density", DENSITY)))
		below = clampi(ceili(-lo / span * cell), 0, cell / 2)
		camera.size = span
		centre = span / 2.0 - span * below / cell
	viewport.size = Vector2i(cell * SS, cell * SS)

	var columns := 0
	for a in anims:
		columns += a[2]
	var sheet := Image.create(cell * columns, cell * dirs, false, Image.FORMAT_RGBA8)
	var column := 0
	var ms_of := [] # each animation's ms a column: its own length over its columns, where 0
	for a in anims:
		var anim: String = a[1].get(s["name"], a[1].get("", ""))
		var length := player.get_animation(anim).length if player and not anim.is_empty() else 0.0
		ms_of.append(a[3] if a[3] > 0 else maxi(1, roundi(length * 1000.0 / a[2])))
		if not held:
			thing.position = Vector3(0, 0, -FALL_BACK) if a[0] == "die" and s["folder"] == "Soldier" else Vector3.ZERO
		for f in a[2]:
			if length > 0.0:
				player.play(anim)
				var at: float = float(f + 1) / a[2] if a.size() > 4 and a[4] else float(f) / a[2]
				player.seek(length * at, true)
				player.pause()
			for d in dirs:
				if not held:
					var angle := deg_to_rad(45.0 * d)
					var tilt := deg_to_rad(s.get("above", 0.0))
					up = Vector3(-sin(angle) * sin(tilt), cos(tilt), -cos(angle) * sin(tilt))
					var toward := Vector3(sin(angle) * cos(tilt), sin(tilt), cos(angle) * cos(tilt))
					var target := up * centre
					camera.position = target + toward * 50
					camera.look_at(target, up)
				await RenderingServer.frame_post_draw
				await RenderingServer.frame_post_draw
				var img := _shrink(viewport.get_texture().get_image(), cell, false, s.get("bold", false))
				if s.get("bold", false):
					img = _bolden(img)
				sheet.blit_rect(img, Rect2i(0, 0, cell, cell), Vector2i(column * cell, d * cell))
			column += 1
	thing.queue_free()
	await process_frame
	var info := { "cell": cell, "span": span, "below": below, "anims": [] }
	if held:
		info["dirs"] = 1
		info["screen"] = true
		info["reach"] = s.get("reach", 1.0)
	for i in anims.size():
		info["anims"].append([anims[i][0], anims[i][2], ms_of[i]])
	return [sheet, info]


## A fire: its flame tongues (no sparks), frame by frame through the loop of its sprite's frames,
## seen from the front. The cell's middle column and bottom row are the fire's origin.
func _render_fire(s: Dictionary) -> Array:
	var flame: Node3D = (load("res://scripts/flame.gd") as GDScript).new()
	flame.setup({ "type": str(s["fire"]) })
	flame.sprites = true
	flame.sparks = false
	flame.sound = false
	viewport.add_child(flame)
	await process_frame
	flame.set_process(false)
	var size: Vector2 = flame.sprite_size
	var lift: float = flame.position.y
	var count: int = flame.sprite_frames.get_frame_count(&"default")
	var fps: float = flame.SPRITE_FPS
	var span := maxf(size.y + lift, size.x * 2.0) * 1.1
	var cell := mini(MAX_CELL, ceili(span / DENSITY))
	viewport.size = Vector2i(cell * SS, cell * SS)
	camera.projection = Camera3D.PROJECTION_ORTHOGONAL
	camera.size = span
	camera.position = Vector3(0, span / 2.0, 50)
	camera.look_at(Vector3(0, span / 2.0, 0))
	var sheet := Image.create(cell * count, cell, false, Image.FORMAT_RGBA8)
	for f in count:
		flame._time = f / fps
		flame._process(0.0)
		await RenderingServer.frame_post_draw
		await RenderingServer.frame_post_draw
		sheet.blit_rect(_shrink(viewport.get_texture().get_image(), cell, true),
				Rect2i(0, 0, cell, cell), Vector2i(f * cell, 0))
	flame.queue_free()
	await process_frame
	var info := { "cell": cell, "span": span, "below": 0, "dirs": 1, "blend": "add",
		"anims": [["idle", count, roundi(1000.0 / fps)]] }
	return [sheet, info]


## The portal's swirl: each of its frames on its quad, seen from the front. Its middle is the
## origin, the cell's middle (portal_sprite.gd hangs it 1.8 m over its entity; the builds do too).
func _render_swirl(s: Dictionary) -> Array:
	var swirl: Node3D = (load("res://scenes/entities/portal_sprite.tscn") as PackedScene).instantiate()
	viewport.add_child(swirl)
	await process_frame
	swirl.set_process(false)
	swirl.rotation = Vector3.ZERO
	(swirl.get_node("OmniLight3D") as Node3D).visible = false
	var material: ShaderMaterial = (swirl.get_node("PortalMesh") as MeshInstance3D).material_override
	var textures: Array = swirl.get("_textures")
	var size: float = ((swirl.get_node("PortalMesh") as MeshInstance3D).mesh as QuadMesh).size.x
	var span := size * 1.04
	var cell := mini(MAX_CELL, ceili(span / s.get("density", DENSITY)))
	viewport.size = Vector2i(cell * SS, cell * SS)
	camera.projection = Camera3D.PROJECTION_ORTHOGONAL
	camera.size = span
	camera.position = Vector3(0, 0, 50)
	camera.look_at(Vector3.ZERO)
	var sheet := Image.create(cell * textures.size(), cell, false, Image.FORMAT_RGBA8)
	for f in textures.size():
		material.set_shader_parameter("portal_texture", textures[f])
		await RenderingServer.frame_post_draw
		await RenderingServer.frame_post_draw
		sheet.blit_rect(_shrink(viewport.get_texture().get_image(), cell, true),
				Rect2i(0, 0, cell, cell), Vector2i(f * cell, 0))
	swirl.queue_free()
	await process_frame
	var info := { "cell": cell, "span": span, "below": cell / 2, "dirs": 1, "blend": "add",
		"anims": [["idle", textures.size(), roundi(1000.0 / PortalSprite.FPS)]] }
	return [sheet, info]


## SS x SS pixels to one, by area with alpha weighting. Added (glow): the light the block gives,
## shown where there is any to speak of.
func _shrink(src: Image, cell: int, added := false, bold := false) -> Image:
	src.convert(Image.FORMAT_RGBA8)
	var out := Image.create(cell, cell, false, Image.FORMAT_RGBA8)
	var n := float(SS * SS)
	for y in cell:
		for x in cell:
			var r := 0.0
			var g := 0.0
			var b := 0.0
			var cover := 0.0
			for j in SS:
				for i in SS:
					var c := src.get_pixel(x * SS + i, y * SS + j)
					r += c.r * c.a
					g += c.g * c.a
					b += c.b * c.a
					cover += c.a
			if added:
				var glow := Color(r / n, g / n, b / n, 1.0)
				if maxf(glow.r, maxf(glow.g, glow.b)) > 0.06:
					out.set_pixel(x, y, glow)
			elif cover > 0:
				out.set_pixel(x, y, Color(r / cover, g / cover, b / cover, 1.0 if bold else cover / n))
	return out


## A thin thing made to show: a dark edge a pixel wide round what is drawn (the pixels a bold
## _shrink made whole), so that a blade a pixel across still reads against the ground.
func _bolden(img: Image) -> Image:
	var out := img.duplicate() as Image
	var w := img.get_width()
	var h := img.get_height()
	var edge := Color(0.12, 0.11, 0.1, 1.0)
	for y in h:
		for x in w:
			if img.get_pixel(x, y).a >= 0.5:
				continue
			for o in [Vector2i(1, 0), Vector2i(-1, 0), Vector2i(0, 1), Vector2i(0, -1)]:
				var p: Vector2i = Vector2i(x, y) + o
				if p.x >= 0 and p.y >= 0 and p.x < w and p.y < h and img.get_pixel(p.x, p.y).a >= 0.5:
					out.set_pixel(x, y, edge)
					break
	return out
