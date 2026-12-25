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
	for tile: MeshInstance3D in find_children("*", "MeshInstance3D", true, false):
		var imported := tile.mesh.surface_get_material(0) as BaseMaterial3D
		if imported:
			material.set_shader_parameter("colour_map", imported.albedo_texture)
			tile.set_surface_override_material(0, material)


## Sets `material` to draw with `shader`, one of those on shaders/ground.gdshaderinc.
static func set_ground(material: ShaderMaterial, shader: Shader, sea: float) -> void:
	material.shader = shader
	if Quality.low():
		material.shader = Shader.new()
		material.shader.code = shader.code.replace("shader_type spatial;", "shader_type spatial;\n#define GROUND_PLAIN")
	material.set_shader_parameter("ground_albedo", ALBEDO)
	material.set_shader_parameter("ground_normal", NORMAL)
	material.set_shader_parameter("water_level", sea)
