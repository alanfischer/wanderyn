@tool
extends Node3D
## Terrain Edge Fade
##
## Applies a shader to terrain meshes that fades the edges to transparent,
## blending smoothly into the water.

@export var fade_distance: float = 15.0:  ## Distance from edge where fade begins
	set(value):
		fade_distance = value
		_apply_shader()

@export var terrain_radius: float = 100.0:  ## Approximate radius of terrain from center
	set(value):
		terrain_radius = value
		_apply_shader()

@export var fade_center: Vector3 = Vector3.ZERO:  ## Center point for fade calculation
	set(value):
		fade_center = value
		_apply_shader()

@export var terrain_path: NodePath = "":  ## Path to terrain node to apply fade to
	set(value):
		terrain_path = value
		_apply_shader()

var _original_materials: Dictionary = {}


func _ready() -> void:
	# Wait a frame for scene to be fully loaded
	await get_tree().process_frame
	_apply_shader()


func _apply_shader() -> void:
	if not is_inside_tree():
		return

	# Find terrain node
	var terrain_node: Node = null
	if terrain_path and not terrain_path.is_empty():
		terrain_node = get_node_or_null(terrain_path)

	if terrain_node == null:
		# Try to find by name
		terrain_node = get_parent().find_child("Terrain", true, false)

	if terrain_node == null:
		return

	_process_node(terrain_node)


func _process_node(node: Node) -> void:
	if node is MeshInstance3D:
		_apply_fade_to_mesh(node as MeshInstance3D)

	for child in node.get_children():
		_process_node(child)


func _apply_fade_to_mesh(mesh_instance: MeshInstance3D) -> void:
	if mesh_instance.mesh == null:
		return

	var surface_count = mesh_instance.mesh.get_surface_count()
	for i in range(surface_count):
		var original_mat = mesh_instance.get_active_material(i)
		if original_mat == null:
			continue

		# Store original material if not already stored
		var key = "%s_%d" % [mesh_instance.get_path(), i]
		if not _original_materials.has(key):
			_original_materials[key] = original_mat

		# Create fade shader material
		var fade_mat = _create_fade_material(original_mat)
		mesh_instance.set_surface_override_material(i, fade_mat)


func _create_fade_material(original: Material) -> ShaderMaterial:
	var shader = Shader.new()
	shader.code = """
shader_type spatial;
render_mode blend_mix, depth_draw_opaque, cull_back;

uniform sampler2D albedo_texture : source_color, filter_linear_mipmap;
uniform vec4 albedo_color : source_color = vec4(1.0);
uniform float fade_start = 85.0;  // Distance from center where fade begins
uniform float fade_end = 100.0;   // Distance from center where fully transparent
uniform vec3 fade_center = vec3(0.0);

varying vec3 world_pos;

void vertex() {
	world_pos = (MODEL_MATRIX * vec4(VERTEX, 1.0)).xyz;
}

void fragment() {
	vec4 tex = texture(albedo_texture, UV);
	ALBEDO = tex.rgb * albedo_color.rgb;

	// Calculate distance from center (XZ plane only)
	float dist = length(world_pos.xz - fade_center.xz);

	// Fade based on distance
	float alpha = 1.0 - smoothstep(fade_start, fade_end, dist);
	ALPHA = tex.a * alpha;

	// Discard fully transparent pixels
	if (ALPHA < 0.01) {
		discard;
	}
}
"""

	var mat = ShaderMaterial.new()
	mat.shader = shader

	# Try to get texture from original material
	if original is StandardMaterial3D:
		var std_mat = original as StandardMaterial3D
		if std_mat.albedo_texture:
			mat.set_shader_parameter("albedo_texture", std_mat.albedo_texture)
		mat.set_shader_parameter("albedo_color", std_mat.albedo_color)
	elif original is ShaderMaterial:
		# Try to copy texture parameter
		var shader_mat = original as ShaderMaterial
		var tex = shader_mat.get_shader_parameter("albedo_texture")
		if tex:
			mat.set_shader_parameter("albedo_texture", tex)

	# Set fade parameters
	var fade_start = terrain_radius - fade_distance
	mat.set_shader_parameter("fade_start", fade_start)
	mat.set_shader_parameter("fade_end", terrain_radius)
	mat.set_shader_parameter("fade_center", fade_center)

	return mat
