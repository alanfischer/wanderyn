@tool
extends Node3D
## Dynamic Sky Controller
##
## Time of day, drawn by Overcast's sky (addons/overcast): its colours, clouds and stars follow the
## time. The Weather (OvercastWeather.sun) turns SunLight to the sun by day and the moon by night,
## tints it with the sky's light and dims it under a storm; the light's own colour and energy, as
## saved, are the noon sun's.

const OvercastSky = preload("res://addons/overcast/overcast_sky.gd")
const OvercastMaterials = preload("res://addons/overcast/overcast_materials.gd")
const OvercastClouds = preload("res://addons/overcast/overcast_clouds.gd")

@export_group("Time Settings")
@export var time_of_day: float = 0.3:  ## 0.0 = midnight, 0.5 = noon, 1.0 = midnight
	set(value):
		time_of_day = fmod(value, 1.0)
		if time_of_day < 0:
			time_of_day += 1.0
		_update_sky()

@export var day_length_seconds: float = 1440.0  ## Real seconds for one full day cycle (24 minutes)
@export var auto_cycle: bool = true  ## Whether time advances automatically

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

## The sun's path: overhead at noon, rising in -Z and setting in +Z.
const NOON := Vector3.UP

var sun_light: DirectionalLight3D
var environment: Environment
var sky_material: OvercastSky


func _ready() -> void:
	add_to_group("sky")
	OvercastClouds.set_volumetric(true)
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
		# Real-speed clouds look still; the old fixed drift with the scene's breeze.
		"cloud_speedup": 4.0,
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

	world_env.environment = environment


func _update_cloud_material() -> void:
	if sky_material:
		var amount := cloud_coverage if clouds_enabled else 0.0
		sky_material.cloud_amount = amount
		# Cirrus shows without the low layer now; a clear sky has none.
		sky_material.cirrus_amount = 0.5 if amount > 0.0 else 0.0


func _update_sky() -> void:
	if not is_inside_tree() or sky_material == null:
		return

	sky_material.time_of_day = time_of_day * 24.0
	# The sky's share of the map's lightmaps follows the time too (shaders/goldsrc_hook.gdshaderinc).
	var light := sky_material.scene_light()
	RenderingServer.global_shader_parameter_set(&"wanderyn_sky_light", Vector3(light.r, light.g, light.b))

	if environment:
		environment.ambient_light_energy = lerpf(0.6, 0.2, sky_material.night)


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
