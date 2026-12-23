extends SceneTree
## Works out ahead what a level would as it starts, and saves it beside the level's scene
## (scripts/level_bake.gd): godot --headless --path . -s res://tools/bake_level.gd
## web/build.sh runs it before each export.

const LEVEL := "res://scenes/levels/island.tscn"
## Metres the rain floor's heights are rounded to, for the file to compress to half its size.
const ROUND := 1.0 / 128.0
const FRAMES := 600  # to wait for the level at most


func _initialize() -> void:
	change_scene_to_file(LEVEL)
	_bake()


func _bake() -> void:
	var weather: Node
	for i in FRAMES:
		await physics_frame
		weather = current_scene.get_node_or_null("Weather") if current_scene else null
		if weather and weather.rain_floor:
			break
	if weather == null or weather.rain_floor == null:
		return _fail("no rain floor")
	var bake: Resource = load("res://scripts/level_bake.gd").new()
	bake.rain_floor = weather.rain_floor
	for image: Image in [bake.rain_floor.image, bake.rain_floor.under]:
		_round(image)
	bake.chunks = current_scene.get_node("GroundCover").lay()
	if bake.chunks.is_empty():
		return _fail("no ground cover")
	var path: String = bake.path_for(LEVEL)
	var err := ResourceSaver.save(bake, path, ResourceSaver.FLAG_COMPRESS)
	if err != OK:
		return _fail("cannot save %s: %s" % [path, error_string(err)])
	print("Baked %s: %d chunks" % [path, bake.chunks.size()])
	quit()


func _round(image: Image) -> void:
	var values := image.get_data().to_float32_array()
	for i in values.size():
		values[i] = snappedf(values[i], ROUND)
	image.set_data(image.get_width(), image.get_height(), false, image.get_format(), values.to_byte_array())


func _fail(why: String) -> void:
	printerr("bake_level: ", why)
	quit(1)
