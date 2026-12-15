@tool
extends MeshInstance3D
## Animated Water Plane
##
## Creates a large water surface with animated texture scrolling. It is opaque, so screen-space
## reflections take it; the shallows show the terrain under them, read from the terrain's own
## heights and colour, fading into the deep by how much water lies over it.

@export var water_size: float = 10000.0:
	set(value):
		water_size = value
		_update_mesh()

@export var water_level: float = 30.0:
	set(value):
		water_level = value
		position.y = water_level

@export var texture_scale: float = 100.0:
	set(value):
		texture_scale = value
		_update_material()

@export var scroll_speed: Vector2 = Vector2(0.02, 0.01)
@export var water_color: Color = Color(0.2, 0.4, 0.5, 0.7)
## The terrain whose seabed shows through the shallows: its HeightMapShape3D gives the depth.
@export var terrain: Node3D:
	set(value):
		terrain = value
		_update_material()
## Metres of water through which a third of the bed's light still shows.
@export var clarity := 1.2

var time: float = 0.0


func _ready() -> void:
	add_to_group("water")
	_update_mesh()
	_update_material()


func _process(delta: float) -> void:
	if Engine.is_editor_hint():
		return

	time += delta
	if material_override:
		var mat = material_override as ShaderMaterial
		if mat:
			mat.set_shader_parameter("time", time)


func _update_mesh() -> void:
	var plane = PlaneMesh.new()
	plane.size = Vector2(water_size, water_size)
	plane.subdivide_width = 1
	plane.subdivide_depth = 1
	mesh = plane
	position.y = water_level


func _update_material() -> void:
	var shader = Shader.new()
	shader.code = """
shader_type spatial;
render_mode blend_mix, depth_draw_opaque, cull_back, diffuse_burley, specular_schlick_ggx;

uniform sampler2D water_texture : source_color, filter_linear_mipmap, repeat_enable;
uniform vec4 water_color : source_color = vec4(0.2, 0.4, 0.5, 0.7);
uniform float texture_scale = 100.0;
uniform vec2 scroll_speed = vec2(0.02, 0.01);
uniform float time = 0.0;
uniform float clarity = 1.2;
uniform sampler2D terrain_heights : filter_linear, repeat_disable;
uniform sampler2D terrain_albedo : source_color, filter_linear_mipmap, repeat_disable;
uniform mat4 terrain_from_world;
uniform vec2 terrain_size = vec2(0.0);
uniform vec2 terrain_uv_lo = vec2(0.0);  // the colour map at the grid's first point
uniform vec2 terrain_uv_hi = vec2(1.0);  // and at its last
uniform vec2 terrain_y = vec2(0.0);  // world height = grid height * x + y
// Waves run with the island's breeze; their RMS slope is a near-calm evening's (Cox-Munk, ~1 m/s).
uniform vec2 wind_dir = vec2(-0.95, -0.32);
uniform float wave_slope = 0.1;

varying vec3 world_vertex;

const int OCTAVES = 7;

vec2 wave_hash(vec2 p) {
	p = vec2(dot(p, vec2(127.1, 311.7)), dot(p, vec2(269.5, 183.3)));
	return fract(sin(p) * 43758.5453) * 2.0 - 1.0;
}

// Gradient noise's slope (its derivative), after Inigo Quilez: no pattern to repeat.
vec2 wave_noise_slope(vec2 p) {
	vec2 i = floor(p);
	vec2 f = fract(p);
	vec2 u = f * f * f * (f * (f * 6.0 - 15.0) + 10.0);
	vec2 du = 30.0 * f * f * (f * (f - 2.0) + 1.0);
	vec2 ga = wave_hash(i);
	vec2 gb = wave_hash(i + vec2(1.0, 0.0));
	vec2 gc = wave_hash(i + vec2(0.0, 1.0));
	vec2 gd = wave_hash(i + vec2(1.0, 1.0));
	float va = dot(ga, f);
	float vb = dot(gb, f - vec2(1.0, 0.0));
	float vc = dot(gc, f - vec2(0.0, 1.0));
	float vd = dot(gd, f - vec2(1.0, 1.0));
	return ga + u.x * (gb - ga) + u.y * (gc - ga) + u.x * u.y * (ga - gb - gc + gd)
		+ du * (u.yx * (va - vb - vc + vd) + vec2(vb, vc) - va);
}

void vertex() {
	// Subtle wave animation
	float wave = sin(VERTEX.x * 0.2 + time) * cos(VERTEX.z * 0.2 + time * 0.7) * 0.1;
	VERTEX.y += wave;
	world_vertex = (MODEL_MATRIX * vec4(VERTEX, 1.0)).xyz;
}

void fragment() {
	vec2 uv1 = UV * texture_scale + scroll_speed * time;
	vec2 uv2 = UV * texture_scale * 0.8 - scroll_speed * time * 1.3;

	vec4 tex1 = texture(water_texture, uv1);
	vec4 tex2 = texture(water_texture, uv2);

	vec3 blended = mix(tex1.rgb, tex2.rgb, 0.5);
	vec3 final_color = blended * water_color.rgb;

	// The bed under the shallows, through the water the eye looks along to it.
	if (terrain_size.x > 1.0) {
		vec2 cell = (terrain_from_world * vec4(world_vertex, 1.0)).xz + (terrain_size - 1.0) * 0.5;
		if (all(greaterThanEqual(cell, vec2(0.0))) && all(lessThanEqual(cell, terrain_size - 1.0))) {
			float bed_y = texture(terrain_heights, (cell + 0.5) / terrain_size).r * terrain_y.x + terrain_y.y;
			float depth = max(world_vertex.y - bed_y, 0.0);
			vec3 eye = normalize(CAMERA_POSITION_WORLD - world_vertex);
			float path = depth / max(eye.y, 0.2);
			vec3 bed = texture(terrain_albedo, mix(terrain_uv_lo, terrain_uv_hi, cell / (terrain_size - 1.0))).rgb;
			// The water takes the red first.
			vec3 through = exp(-path / (clarity * vec3(0.6, 1.0, 1.2)));
			final_color = mix(final_color, bed * vec3(0.75, 0.9, 0.85), through);
		}
	}

	// The sun's glitter: wave facets tilted toward it. A wave too fine for its pixel gives its
	// slope to the roughness, so near glints blur into a smooth path toward the horizon.
	vec2 p = world_vertex.xz;
	float foot = length(fwidth(p));
	vec2 along = normalize(wind_dir);
	vec2 across = vec2(-along.y, along.x);
	// Wind frame, crests drawn out across the wind.
	vec2 q = vec2(dot(p, along), dot(p, across) * 0.45);
	vec2 slope = vec2(0.0);
	float lost = 0.0;
	float wl = 7.0;
	for (int i = 0; i < OCTAVES; i++) {
		float k = TAU / wl;
		float s = wave_slope * 0.72;
		float keep = 1.0 - smoothstep(0.15, 0.5, foot / wl);
		// Each layer turned a little and riding the wind at its waves' speed.
		float turn = float(i) * 0.7;
		mat2 r = mat2(vec2(cos(turn), sin(turn)), vec2(-sin(turn), cos(turn)));
		vec2 at = r * (q / wl) + vec2(sqrt(9.81 / k) * time / wl, float(i) * 17.3);
		vec2 g = wave_noise_slope(at) * s * keep;
		g = transpose(r) * g;
		slope += g.x * along + g.y * 0.45 * across;
		lost += 0.5 * s * s * (1.0 - keep * keep);
		wl *= 0.55;
	}
	NORMAL = normalize((VIEW_MATRIX * vec4(-slope.x, 1.0, -slope.y, 0.0)).xyz);

	ALBEDO = final_color;
	// Only part of what the lost waves would blur: all of it smears the screen-space reflections
	// away, where a sea breaks them into streaks.
	ROUGHNESS = sqrt(sqrt(0.0004 + 0.3 * lost));
	METALLIC = 0.0;
	SPECULAR = 0.8;
}
"""

	var mat = ShaderMaterial.new()
	mat.shader = shader

	# Load water texture
	var tex = load("res://assets/textures/water1.bmp")
	if tex:
		mat.set_shader_parameter("water_texture", tex)

	mat.set_shader_parameter("water_color", water_color)
	mat.set_shader_parameter("texture_scale", texture_scale)
	mat.set_shader_parameter("scroll_speed", scroll_speed)
	mat.set_shader_parameter("time", 0.0)
	mat.set_shader_parameter("clarity", clarity)
	_bind_terrain(mat)

	material_override = mat


## The terrain's heights and colour, and how world positions map onto its grid.
func _bind_terrain(mat: ShaderMaterial) -> void:
	# Bound again at _ready once all is in the tree; the export's setter runs before.
	if terrain == null or not terrain.is_inside_tree():
		return
	var col: CollisionShape3D = null
	for node in terrain.find_children("*", "CollisionShape3D", true, false):
		if node.shape is HeightMapShape3D:
			col = node
			break
	var mi := terrain.find_children("*", "MeshInstance3D", true, false)
	if col == null or mi.is_empty():
		return
	var shape := col.shape as HeightMapShape3D
	var heights := Image.create_from_data(shape.map_width, shape.map_depth, false, Image.FORMAT_RF,
		shape.map_data.to_byte_array())
	var to_world := col.global_transform
	mat.set_shader_parameter("terrain_heights", ImageTexture.create_from_image(heights))
	mat.set_shader_parameter("terrain_from_world", Projection(to_world.affine_inverse()))
	mat.set_shader_parameter("terrain_size", Vector2(shape.map_width, shape.map_depth))
	mat.set_shader_parameter("terrain_y", Vector2(to_world.basis.y.y, to_world.origin.y))
	mat.set_shader_parameter("terrain_uv_lo", col.get_meta("uv_lo", Vector2.ZERO))
	mat.set_shader_parameter("terrain_uv_hi", col.get_meta("uv_hi", Vector2.ONE))
	var surface := (mi[0] as MeshInstance3D).mesh.surface_get_material(0) as BaseMaterial3D
	if surface:
		mat.set_shader_parameter("terrain_albedo", surface.albedo_texture)

