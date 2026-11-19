@tool
extends MeshInstance3D
## Animated Water Plane
##
## Creates a large water surface with animated texture scrolling.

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
@export var opacity_distance: float = 80.0  ## Distance at which water becomes fully opaque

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
uniform float opacity_distance = 80.0;
// Waves run with the island's breeze; their RMS slope is a light wind's (Cox-Munk, ~3 m/s).
uniform vec2 wind_dir = vec2(-0.95, -0.32);
uniform float wave_slope = 0.13;

varying vec3 world_vertex;

const int WAVES = 16;

vec2 wave_hash(float n) {
	return fract(sin(vec2(n * 12.9898, n * 78.233)) * 43758.5453);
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

	// Calculate distance from camera (XZ plane)
	float dist = length(world_vertex.xz - CAMERA_POSITION_WORLD.xz);

	// Fade from base alpha to fully opaque based on distance
	float alpha = mix(water_color.a, 1.0, smoothstep(0.0, opacity_distance, dist));

	// The sun's glitter: wave facets tilted toward it. A wave too fine for its pixel gives its
	// slope to the roughness, so near glints blur into a smooth path toward the horizon.
	vec2 p = world_vertex.xz;
	float foot = length(fwidth(p));
	float wind_ang = atan(wind_dir.y, wind_dir.x);
	vec2 slope = vec2(0.0);
	float lost = 0.0;
	for (int i = 0; i < WAVES; i++) {
		float fi = float(i);
		vec2 h = wave_hash(fi + 1.0);
		float wl = 9.0 * pow(0.76, fi) * (0.8 + 0.4 * fract(h.x * 7.31));
		float k = TAU / wl;
		float ang = wind_ang + (h.x - 0.5) * 2.4;
		vec2 d = vec2(cos(ang), sin(ang));
		float s = wave_slope * sqrt(2.0 / float(WAVES)) * (0.6 + 0.8 * h.y);
		float keep = 1.0 - smoothstep(0.15, 0.5, foot / wl);
		slope += d * s * keep * cos(dot(d, p) * k - sqrt(9.81 * k) * time + h.y * TAU);
		lost += 0.5 * s * s * (1.0 - keep * keep);
	}
	NORMAL = normalize((VIEW_MATRIX * vec4(-slope.x, 1.0, -slope.y, 0.0)).xyz);

	ALBEDO = final_color;
	ALPHA = alpha;
	ROUGHNESS = sqrt(sqrt(0.0004 + 2.0 * lost));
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
	mat.set_shader_parameter("opacity_distance", opacity_distance)

	material_override = mat
