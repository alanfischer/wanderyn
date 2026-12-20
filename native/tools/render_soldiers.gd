extends SceneTree
## The soldiers' sprite sheets for the native builds, rendered from the game's own soldier: its
## model, skins, sword and animations (scenes/entities/soldier.tscn). Run from the project's
## folder, with a display (xvfb-run on a server):
##
##     godot --rendering-driver opengl3 --path . -s native/tools/render_soldiers.gd
##
## It writes assets/sprites/Soldier/<name>.png for Bob, Jeff and Fred: 8 rows, one for each
## direction the soldier is seen from (row k: from k * 45 degrees counterclockwise of the way it
## faces, seen from above), and a column for each frame of the animations in ANIMS, in order.
## A cell is CELL_W x CELL_H of the native builds' pixels, which are twice as wide as tall: it
## covers SPAN metres each way, the feet on its bottom row. native/tools/sprites.py turns the
## sheets into the builds' sprite data, against the map's palette.

const NAMES := ["Bob", "Jeff", "Fred"]
const BODIES := { "Bob": 0, "Jeff": 2, "Fred": 1 } # the island's soldiers' "body" keys
## name, then the animation each soldier plays for it, then frames taken evenly over its length.
## Bob carries no sword, so stands as idle1; the others stand holding theirs.
const ANIMS := [
	["idle", { "Bob": "idle1", "": "swordHoldStand" }, 1],
	["run", { "": "run" }, 6],
	["talk", { "": "talk" }, 3],
]
const CELL_W := 32
const CELL_H := 64
const SPAN := 2.2 # metres a cell covers, up and across
const SS := 8 # rendered SS times finer across and SS / 2 up, then averaged down

var viewport: SubViewport
var camera: Camera3D


func _initialize() -> void:
	viewport = SubViewport.new()
	viewport.size = Vector2i(CELL_W * SS, CELL_H * SS / 2)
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
	camera.size = SPAN
	viewport.add_child(camera)
	var light := DirectionalLight3D.new()
	light.light_energy = 0.8
	camera.add_child(light)
	light.rotation_degrees = Vector3(-35, 30, 0) # from over the viewer's shoulder
	_render_all.call_deferred()


func _render_all() -> void:
	for soldier_name in NAMES:
		var sheet := await _render(soldier_name)
		var path := "res://assets/sprites/Soldier/%s.png" % soldier_name.to_lower()
		DirAccess.make_dir_recursive_absolute(ProjectSettings.globalize_path(path.get_base_dir()))
		sheet.save_png(ProjectSettings.globalize_path(path))
		print("wrote ", path, " ", sheet.get_size())
	quit()


func _render(soldier_name: String) -> Image:
	var soldier: Node3D = (load("res://scenes/entities/soldier.tscn") as PackedScene).instantiate()
	soldier.setup({ "targetname": soldier_name, "body": str(BODIES[soldier_name]) })
	viewport.add_child(soldier)
	await process_frame
	soldier.set_physics_process(false)
	soldier.set_process(false)
	var player: AnimationPlayer = soldier.animation_player
	var columns := 0
	for a in ANIMS:
		columns += a[2]
	var sheet := Image.create(CELL_W * columns, CELL_H * 8, false, Image.FORMAT_RGBA8)
	var column := 0
	for a in ANIMS:
		var anim: String = a[1].get(soldier_name, a[1][""])
		var length := player.get_animation(anim).length
		for f in a[2]:
			player.play(anim)
			player.seek(length * f / a[2], true)
			player.pause()
			for d in 8:
				var angle := deg_to_rad(45.0 * d)
				camera.position = Vector3(sin(angle) * 10, SPAN / 2, cos(angle) * 10)
				camera.look_at(Vector3(0, SPAN / 2, 0))
				await RenderingServer.frame_post_draw
				await RenderingServer.frame_post_draw
				sheet.blit_rect(_shrink(viewport.get_texture().get_image()),
						Rect2i(0, 0, CELL_W, CELL_H), Vector2i(column * CELL_W, d * CELL_H))
			column += 1
	soldier.queue_free()
	await process_frame
	return sheet


## SS x SS / 2 pixels to one, by area with alpha weighting: what lies on a wide native pixel.
func _shrink(src: Image) -> Image:
	src.convert(Image.FORMAT_RGBA8)
	var out := Image.create(CELL_W, CELL_H, false, Image.FORMAT_RGBA8)
	var sy := SS / 2
	for y in CELL_H:
		for x in CELL_W:
			var r := 0.0
			var g := 0.0
			var b := 0.0
			var cover := 0.0
			for j in sy:
				for i in SS:
					var c := src.get_pixel(x * SS + i, y * sy + j)
					r += c.r * c.a
					g += c.g * c.a
					b += c.b * c.a
					cover += c.a
			if cover > 0:
				out.set_pixel(x, y, Color(r / cover, g / cover, b / cover, cover / (SS * sy)))
	return out
