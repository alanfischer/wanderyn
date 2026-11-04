@tool
extends Node3D
## Dynamic Sky Controller
##
## Time of day with sun/moon rotation, drawn by Overcast's sky (addons/overcast): its colours,
## clouds and stars follow the time; this node turns the sun light and the fog to match.

const OvercastSky = preload("res://addons/overcast/overcast_sky.gd")
const OvercastMaterials = preload("res://addons/overcast/overcast_materials.gd")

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
@export var sunset_horizon_color: Color = Color(0.9, 0.5, 0.2, 1.0)
@export var night_top_color: Color = Color(0.02, 0.02, 0.05, 1.0)
@export var night_horizon_color: Color = Color(0.05, 0.05, 0.1, 1.0)

@export_group("Clouds")
@export var clouds_enabled: bool = true:
	set(value):
		clouds_enabled = value
		_update_cloud_material()
@export var cloud_coverage: float = 0.5:  ## 0.0 = clear, 1.0 = overcast
	set(value):
		cloud_coverage = clampf(value, 0.0, 1.0)
		_update_cloud_material()

@export_group("Fog")
@export var is_outdoor: bool = false:  ## Enable fog for outdoor levels
	set(value):
		is_outdoor = value
		_update_fog()

## Fog distances (adjusted for Godot world scale)
const FOG_BEGIN: float = 40.0
const FOG_END: float = 60.0
## The sun's path: overhead at noon, rising in -Z and setting in +Z.
const NOON := Vector3.UP

var sun_light: DirectionalLight3D
var environment: Environment
var sky_material: OvercastSky


func _ready() -> void:
	add_to_group("sky")
	_setup_sky()
	_update_sky()
	if not Engine.is_editor_hint():
		# Cloud shadows on the level's StandardMaterial3Ds, and on whatever spawns into it later.
		OvercastMaterials.watch(get_parent())


func _process(delta: float) -> void:
	if Engine.is_editor_hint():
		return

	if auto_cycle and day_length_seconds > 0:
		time_of_day += delta / day_length_seconds
		if time_of_day >= 1.0:
			time_of_day -= 1.0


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
	sun_light.sky_mode = DirectionalLight3D.SKY_MODE_LIGHT_ONLY  # Overcast draws its own sun

	# Find or create WorldEnvironment
	var world_env = _find_or_create_child("SkyEnvironment", WorldEnvironment)

	sky_material = OvercastSky.new({
		"sun_dir": NOON,
		"zenith_color": day_top_color,
		"horizon_color": day_horizon_color,
		"dusk_color": sunset_horizon_color,
		"night_zenith_color": night_top_color,
		"night_horizon_color": night_horizon_color,
		# Godot's ProceduralSkyMaterial reached the zenith blue just above the horizon.
		"horizon_falloff": 0.35,
	})
	_update_cloud_material()

	environment = sky_material.make_environment()
	environment.sky.radiance_size = Sky.RADIANCE_SIZE_256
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


func _update_cloud_material() -> void:
	if sky_material:
		sky_material.cloud_amount = cloud_coverage if clouds_enabled else 0.0


func _update_sky() -> void:
	if not is_inside_tree() or sky_material == null:
		return

	sky_material.time_of_day = time_of_day * 24.0
	var sun_dir := OvercastSky.sun_at(NOON, sky_material.time_of_day)
	# The sky's share of the map's lightmaps follows the time too (shaders/goldsrc_hook.gdshaderinc).
	var light := sky_material.scene_light()
	RenderingServer.global_shader_parameter_set(&"wanderyn_sky_light", Vector3(light.r, light.g, light.b))

	# Update sun light direction and properties
	if sun_light:
		# Sun is above horizon when y > 0
		var sun_height = sun_dir.y
		var is_day = sun_height > 0
		var toward := sun_dir if is_day else -sun_dir
		sun_light.look_at_from_position(Vector3.ZERO, -toward, Vector3.UP if absf(toward.y) < 0.999 else Vector3.FORWARD)

		if is_day:
			sun_light.light_color = sun_color
			sun_light.light_energy = sun_energy * clampf(sun_height * 2.0, 0.0, 1.0)
		else:
			# Night - minimal light
			sun_light.light_color = moon_color
			sun_light.light_energy = moon_energy * clampf(-sun_height * 2.0, 0.0, 1.0)

	# Update environment
	if environment:
		var sun_height = sun_dir.y
		var ambient_energy = lerpf(0.2, 0.6, clampf(sun_height + 0.5, 0.0, 1.0))
		environment.ambient_light_energy = ambient_energy

		# Update fog color to match sky (original: FogColorRenderState(skyColor))
		if is_outdoor and environment.fog_enabled:
			environment.fog_light_color = get_sky_color()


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
		environment.fog_light_color = get_sky_color()
	else:
		# Disable fog for indoor levels
		environment.fog_enabled = false


func get_sky_color() -> Color:
	## Returns the current sky horizon color (used for fog color in original)
	if sky_material:
		return sky_material.horizon_now()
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
