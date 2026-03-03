@tool
extends Node3D
## Dynamic Sky Controller
##
## Implements a time-of-day system with sun/moon rotation,
## dynamic sky colors, and stars at night.

@export_group("Time Settings")
@export var time_of_day: float = 0.3:  ## 0.0 = midnight, 0.5 = noon, 1.0 = midnight
	set(value):
		time_of_day = fmod(value, 1.0)
		if time_of_day < 0:
			time_of_day += 1.0
		_update_sky()

@export var day_length_seconds: float = 1440.0  ## Real seconds for one full day cycle (24 minutes)
@export var auto_cycle: bool = true  ## Whether time advances automatically

@export_group("Sun/Moon")
@export var sun_color: Color = Color(1.0, 0.95, 0.85, 1.0)
@export var moon_color: Color = Color(0.7, 0.75, 0.9, 1.0)
@export var sun_energy: float = 1.5
@export var moon_energy: float = 0.3

@export_group("Sky Colors")
@export var day_top_color: Color = Color(0.3, 0.5, 0.8, 1.0)
@export var day_horizon_color: Color = Color(0.6, 0.7, 0.85, 1.0)
@export var sunset_top_color: Color = Color(0.2, 0.2, 0.4, 1.0)
@export var sunset_horizon_color: Color = Color(0.9, 0.5, 0.2, 1.0)
@export var night_top_color: Color = Color(0.02, 0.02, 0.05, 1.0)
@export var night_horizon_color: Color = Color(0.05, 0.05, 0.1, 1.0)

@export_group("Clouds")
@export var clouds_enabled: bool = true
@export var cloud_speed: float = 0.01
@export var cloud_coverage: float = 0.5:  ## 0.0 = clear, 1.0 = overcast
	set(value):
		cloud_coverage = clampf(value, 0.0, 1.0)
		_update_cloud_material()
@export var cloud_color: Color = Color(1.0, 1.0, 1.0, 0.8)

@export_group("Fog")
@export var is_outdoor: bool = false:  ## Enable fog for outdoor levels
	set(value):
		is_outdoor = value
		_update_fog()

## Fog distances (adjusted for Godot world scale)
const FOG_BEGIN: float = 40.0
const FOG_END: float = 60.0
const CLOUD_DOME_RADIUS: float = 500.0

var sun_light: DirectionalLight3D
var environment: Environment
var sky_material: ProceduralSkyMaterial
var cloud_dome: MeshInstance3D
var cloud_material: ShaderMaterial
var cloud_time: float = 0.0


func _ready() -> void:
	add_to_group("sky")
	_setup_sky()
	_update_sky()


func _process(delta: float) -> void:
	if Engine.is_editor_hint():
		return

	if auto_cycle and day_length_seconds > 0:
		time_of_day += delta / day_length_seconds
		if time_of_day >= 1.0:
			time_of_day -= 1.0

	# Animate clouds
	if clouds_enabled and cloud_material:
		cloud_time += delta * cloud_speed
		cloud_material.set_shader_parameter("time", cloud_time)


func _setup_sky() -> void:
	# Find or create DirectionalLight3D for sun
	sun_light = _find_or_create_child("SunLight", DirectionalLight3D)
	sun_light.shadow_enabled = true
	sun_light.directional_shadow_max_distance = 100.0
	sun_light.directional_shadow_split_1 = 0.1
	sun_light.directional_shadow_split_2 = 0.2
	sun_light.directional_shadow_split_3 = 0.5
	sun_light.shadow_bias = 0.1
	sun_light.light_angular_distance = 1.0  # Soft sun shadows
	sun_light.sky_mode = DirectionalLight3D.SKY_MODE_LIGHT_AND_SKY  # Affects sky rendering

	# Find or create WorldEnvironment
	var world_env = _find_or_create_child("SkyEnvironment", WorldEnvironment)

	# Create sky material with better sun
	sky_material = ProceduralSkyMaterial.new()
	sky_material.sky_top_color = day_top_color
	sky_material.sky_horizon_color = day_horizon_color
	sky_material.ground_bottom_color = Color(0.2, 0.3, 0.2, 1)
	sky_material.ground_horizon_color = Color(0.4, 0.5, 0.4, 1)
	sky_material.sun_angle_max = 5.0  # Smaller, more defined sun disk
	sky_material.sun_curve = 0.1  # Sharper sun edge

	var sky = Sky.new()
	sky.sky_material = sky_material
	sky.radiance_size = Sky.RADIANCE_SIZE_256

	environment = Environment.new()
	environment.background_mode = Environment.BG_SKY
	environment.sky = sky
	environment.ambient_light_source = Environment.AMBIENT_SOURCE_SKY
	environment.ambient_light_energy = 0.6
	environment.tonemap_mode = Environment.TONE_MAPPER_ACES
	environment.tonemap_white = 6.0  # Better highlights
	environment.ssao_enabled = true
	environment.glow_enabled = true
	environment.glow_intensity = 0.8
	environment.glow_bloom = 0.3
	environment.glow_blend_mode = Environment.GLOW_BLEND_MODE_SOFTLIGHT
	environment.glow_hdr_threshold = 0.8  # Lower threshold to catch sun

	# Fog is configured separately based on is_outdoor
	_update_fog()

	world_env.environment = environment

	# Create cloud dome
	if clouds_enabled:
		_setup_clouds()


func _setup_clouds() -> void:
	cloud_dome = _find_or_create_child("CloudDome", MeshInstance3D) as MeshInstance3D

	# Create hemisphere mesh for clouds
	var sphere = SphereMesh.new()
	sphere.radius = CLOUD_DOME_RADIUS
	sphere.height = CLOUD_DOME_RADIUS  # Half sphere
	sphere.radial_segments = 32
	sphere.rings = 16
	cloud_dome.mesh = sphere
	cloud_dome.position.y = -50  # Offset down so clouds appear at horizon level

	# Create cloud shader
	var shader = Shader.new()
	shader.code = """
shader_type spatial;
render_mode blend_mix, depth_draw_opaque, cull_front, unshaded;

uniform float time = 0.0;
uniform float coverage = 0.5;
uniform vec4 cloud_color : source_color = vec4(1.0, 1.0, 1.0, 0.8);
uniform vec4 sky_color : source_color = vec4(0.4, 0.6, 0.9, 1.0);

// Simplex noise functions
vec3 mod289(vec3 x) { return x - floor(x * (1.0 / 289.0)) * 289.0; }
vec2 mod289_2(vec2 x) { return x - floor(x * (1.0 / 289.0)) * 289.0; }
vec3 permute(vec3 x) { return mod289(((x * 34.0) + 1.0) * x); }

float snoise(vec2 v) {
	const vec4 C = vec4(0.211324865405187, 0.366025403784439, -0.577350269189626, 0.024390243902439);
	vec2 i = floor(v + dot(v, C.yy));
	vec2 x0 = v - i + dot(i, C.xx);
	vec2 i1 = (x0.x > x0.y) ? vec2(1.0, 0.0) : vec2(0.0, 1.0);
	vec4 x12 = x0.xyxy + C.xxzz;
	x12.xy -= i1;
	i = mod289_2(i);
	vec3 p = permute(permute(i.y + vec3(0.0, i1.y, 1.0)) + i.x + vec3(0.0, i1.x, 1.0));
	vec3 m = max(0.5 - vec3(dot(x0, x0), dot(x12.xy, x12.xy), dot(x12.zw, x12.zw)), 0.0);
	m = m * m;
	m = m * m;
	vec3 x = 2.0 * fract(p * C.www) - 1.0;
	vec3 h = abs(x) - 0.5;
	vec3 ox = floor(x + 0.5);
	vec3 a0 = x - ox;
	m *= 1.79284291400159 - 0.85373472095314 * (a0 * a0 + h * h);
	vec3 g;
	g.x = a0.x * x0.x + h.x * x0.y;
	g.yz = a0.yz * x12.xz + h.yz * x12.yw;
	return 130.0 * dot(m, g);
}

float fbm(vec2 p) {
	float f = 0.0;
	f += 0.5000 * snoise(p); p *= 2.02;
	f += 0.2500 * snoise(p); p *= 2.03;
	f += 0.1250 * snoise(p); p *= 2.01;
	f += 0.0625 * snoise(p);
	return f / 0.9375;
}

varying vec3 world_pos;

void vertex() {
	// Pass world position to fragment shader
	world_pos = (MODEL_MATRIX * vec4(VERTEX, 1.0)).xyz;
}

void fragment() {
	// Use world position for cloud direction (not view-space)
	vec3 dir = normalize(world_pos);

	// Only render clouds in upper hemisphere
	if (dir.y < 0.05) {
		discard;
	}

	// Project to flat plane for cloud coords
	vec2 cloud_uv = dir.xz / (dir.y + 0.1) * 0.3;
	cloud_uv += time * vec2(1.0, 0.3);

	// Generate cloud pattern
	float n = fbm(cloud_uv * 3.0);
	n = (n + 1.0) * 0.5; // Remap to 0-1

	// Apply coverage threshold
	float threshold = 1.0 - coverage;
	float cloud = smoothstep(threshold, threshold + 0.3, n);

	// Fade clouds near horizon
	float horizon_fade = smoothstep(0.05, 0.3, dir.y);
	cloud *= horizon_fade;

	ALBEDO = cloud_color.rgb;
	ALPHA = cloud * cloud_color.a;
}
"""

	cloud_material = ShaderMaterial.new()
	cloud_material.shader = shader
	cloud_material.set_shader_parameter("coverage", cloud_coverage)
	cloud_material.set_shader_parameter("cloud_color", cloud_color)
	cloud_material.set_shader_parameter("time", 0.0)

	cloud_dome.material_override = cloud_material
	cloud_dome.cast_shadow = GeometryInstance3D.SHADOW_CASTING_SETTING_OFF


func _update_cloud_material() -> void:
	if cloud_material:
		cloud_material.set_shader_parameter("coverage", cloud_coverage)
		cloud_material.set_shader_parameter("cloud_color", cloud_color)


func _update_sky() -> void:
	if not is_inside_tree():
		return

	# Calculate sun angle (0 = midnight, 0.5 = noon)
	var sun_angle = time_of_day * TAU - PI / 2.0

	# Sun/moon positions rotate around X axis (east-west)
	var sun_dir = Vector3(
		0,
		sin(sun_angle),
		-cos(sun_angle)
	).normalized()

	# Update sun light direction and properties
	if sun_light:
		sun_light.look_at_from_position(Vector3.ZERO, -sun_dir, Vector3.UP)

		# Sun is above horizon when y > 0
		var sun_height = sun_dir.y
		var is_day = sun_height > 0

		if is_day:
			sun_light.light_color = sun_color
			sun_light.light_energy = sun_energy * clampf(sun_height * 2.0, 0.0, 1.0)
		else:
			# Night - minimal light
			sun_light.light_color = moon_color
			sun_light.light_energy = moon_energy * clampf(-sun_height * 2.0, 0.0, 1.0)

	# Update sky colors based on time
	if sky_material:
		var sun_height = sun_dir.y

		var top_color: Color
		var horizon_color: Color

		if sun_height > 0.2:
			# Full day
			top_color = day_top_color
			horizon_color = day_horizon_color
		elif sun_height > -0.1:
			# Sunrise/sunset transition
			var t = (sun_height + 0.1) / 0.3
			if sun_height > 0:
				# Approaching full day
				top_color = sunset_top_color.lerp(day_top_color, t)
				horizon_color = sunset_horizon_color.lerp(day_horizon_color, t)
			else:
				# Approaching night
				top_color = night_top_color.lerp(sunset_top_color, (sun_height + 0.1) / 0.1)
				horizon_color = night_horizon_color.lerp(sunset_horizon_color, (sun_height + 0.1) / 0.1)
		else:
			# Night
			top_color = night_top_color
			horizon_color = night_horizon_color

		sky_material.sky_top_color = top_color
		sky_material.sky_horizon_color = horizon_color

	# Update cloud visibility (fade out at night)
	if cloud_dome and cloud_material:
		var sun_height = sun_dir.y
		var cloud_alpha = clampf(sun_height * 2.0, 0.0, 1.0)
		cloud_dome.visible = cloud_alpha > 0.01
		var color_with_alpha = cloud_color
		color_with_alpha.a = cloud_color.a * cloud_alpha
		cloud_material.set_shader_parameter("cloud_color", color_with_alpha)

	# Update environment
	if environment:
		var sun_height = sun_dir.y
		var ambient_energy = lerpf(0.2, 0.6, clampf(sun_height + 0.5, 0.0, 1.0))
		environment.ambient_light_energy = ambient_energy

		# Update fog color to match sky (original: FogColorRenderState(skyColor))
		if is_outdoor and environment.fog_enabled and sky_material:
			environment.fog_light_color = sky_material.sky_horizon_color


func _update_fog() -> void:
	if not environment:
		return

	if is_outdoor:
		# Enable depth-based fog for outdoor levels (matches original FOG_MIN/FOG_MAX)
		environment.fog_enabled = true
		environment.fog_mode = Environment.FOG_MODE_DEPTH
		environment.fog_depth_begin = FOG_BEGIN
		environment.fog_depth_end = FOG_END
		environment.fog_sky_affect = 0.5
		environment.fog_aerial_perspective = 0.5
		# Fog color will be updated in _update_sky() to match sky horizon
		environment.fog_light_color = day_horizon_color
	else:
		# Disable fog for indoor levels
		environment.fog_enabled = false


func get_sky_color() -> Color:
	## Returns the current sky horizon color (used for fog color in original)
	if sky_material:
		return sky_material.sky_horizon_color
	return day_horizon_color


func _find_or_create_child(child_name: String, type: Variant) -> Node:
	var existing = get_node_or_null(child_name)
	if existing:
		return existing

	var new_node = type.new()
	new_node.name = child_name
	add_child(new_node)
	if Engine.is_editor_hint():
		new_node.owner = get_tree().edited_scene_root
	return new_node
