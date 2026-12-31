extends Node3D
## Draws the terrain with shaders/terrain.gdshader. Its tiles keep the material they were imported
## with underneath (scripts/import/terrain_import.gd), as the colour map in it is what
## scripts/terrain_field.gd reads for the grass and stones.

const SHADER := preload("res://shaders/terrain.gdshader")
const ALBEDO := preload("res://assets/terrain/ground_albedo.webp")
const NORMAL := preload("res://assets/terrain/ground_normal.png")

@export var water_level := -5.0


func _ready() -> void:
	var material := ShaderMaterial.new()
	set_ground(material, SHADER, water_level)
	var map: Texture2D
	for tile: MeshInstance3D in find_children("*", "MeshInstance3D", true, false):
		var imported := tile.mesh.surface_get_material(0) as BaseMaterial3D
		if imported:
			if map == null:
				map = _with_trail(imported.albedo_texture)
				material.set_shader_parameter("colour_map", map)
			tile.set_surface_override_material(0, material)


## The colour map with the path in its alpha, fine enough for the path. In one texture: the browser
## gives the ground's shader few enough.
func _with_trail(colours: Texture2D) -> Texture2D:
	var field := TerrainField.of(self)
	if field == null:
		return colours
	var over := field.bounds()
	var worn := Trail.mask_over(over)
	var map := colours.get_image()
	if map.is_compressed():
		map.decompress()
	map.clear_mipmaps()
	map.convert(Image.FORMAT_RGBA8)
	map.resize(worn.get_width(), worn.get_height(), Image.INTERPOLATE_BILINEAR)
	# uv_lo and uv_hi say which way the map runs: turn the path to lie as it does.
	worn = worn.duplicate()
	if field.uv_lo.x > field.uv_hi.x:
		worn.flip_x()
	if field.uv_lo.y > field.uv_hi.y:
		worn.flip_y()
	var texels := map.get_data()
	var wear := worn.get_data()
	for i in wear.size():
		texels[i * 4 + 3] = wear[i]
	map = Image.create_from_data(map.get_width(), map.get_height(), false, Image.FORMAT_RGBA8, texels)
	map.generate_mipmaps()
	return ImageTexture.create_from_image(map)


## Sets `material` to draw with `shader`, one of those on shaders/ground.gdshaderinc.
static func set_ground(material: ShaderMaterial, shader: Shader, sea: float) -> void:
	var defines: Array[String] = []
	if Quality.low():
		defines.append("GROUND_PLAIN")
	if VR.active:
		defines.append("GROUND_QUICK")
	material.shader = with_defines(shader, defines)
	material.set_shader_parameter("ground_albedo", ALBEDO)
	material.set_shader_parameter("ground_normal", NORMAL)
	material.set_shader_parameter("water_level", sea)


## `shader` with `defines` for its #ifdefs: itself with none.
static func with_defines(shader: Shader, defines: Array[String]) -> Shader:
	if defines.is_empty():
		return shader
	var with := Shader.new()
	with.code = shader.code.replace("shader_type spatial;", "shader_type spatial;\n#define " + "\n#define ".join(defines))
	return with
