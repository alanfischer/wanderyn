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
## How many times over the maps take the night's light, sky and moon: a share of noon's as an eye used
## to the dark sees it. Only where nothing else is that eye: the desktop's auto exposure
## (scripts/lighting.gd) opens up on the whole scene, and with this too the huts stood as bright at
## midnight as at noon, on dark ground.
const MAP_NIGHT := 3.0
## The sky's light on the scene by day and at night (Environment.ambient_light_energy).
const DAY_AMBIENT := 0.6
const NIGHT_AMBIENT := 0.2
## A full moon's light: nearly five times Overcast's own, to see the island by.
const FULL_MOON_LIGHT := Color(0.28, 0.32, 0.5)
## The same where there is no auto exposure (scripts/lighting.gd) to open up in the dark as an eye
## does, so in the browser: some seven times that again, and more of the sky's light, for the slopes
## a moon overhead only grazes.
const PLAIN_MOON_LIGHT := Color(0.7, 0.8, 1.15)
const PLAIN_NIGHT_AMBIENT := 0.9
## The glow of a sky the sun has just left, for the most of a minute at dusk and before dawn when
## neither it nor the moon lights anything: that renderer has next to nothing of so dark a sky's own
## light, and the island went black. At most this share of the sky's light gives way to it.
const PLAIN_TWILIGHT := Color(0.34, 0.35, 0.5)
const PLAIN_TWILIGHT_SHARE := 0.8
## How pale the moon leaves the clouds (Overcast's night_cloud_light) where it is mixed in linear
## light, so on the desktop: at Overcast's own 0.35 they are a day's white clouds on a black sky.
const NIGHT_CLOUDS := 0.05
## The share of that moon the maps take. Their lightmaps hold a day's low sun, full on the huts'
## walls, where the moon stands overhead and only grazes them: all of it washed the wood out white.
const PLAIN_MAP_MOON := 0.2
## And of the day's sun: baked for GoldSrc's screens, twice as bright as the texture and yellow, it
## leaves the pale walls no room under white. (The desktop's maps take the live sun instead.)
const PLAIN_MAP_SUN := Color(0.6, 0.62, 0.85)
## Where the live sun lights the maps there (use_map_sun), the share they keep of the rest of their
## lightmaps' light (shaders/goldsrc_hook.gdshaderinc wanderyn_live_fill).
const PLAIN_MAP_FILL := 0.35
## Seconds between readings of the light probe. Each reading waits for the GPU to finish what it
## has queued, which in a browser (WebGL's readPixels) or a headset stalls the frame, so there it reads seldom:
## the light changes over minutes, and the maps' eases from one reading to the next.
var probe_every := 3.0 if OS.has_feature("web") or OS.has_feature("mobile") else 0.25
## The ground sun_share is worked out for: how much light it gives back, and how squarely it faces
## the sun (the cosine).
const _SHARE_ALBEDO := 0.4
const _SHARE_FACING := 0.7
enum _Probe { NOON, NOON_AGAIN, NOON_READ, LIT, LIT_READ, SKY_READ, IDLE }

var sun_light: DirectionalLight3D
## The sun's whole energy, as the Weather drives it, and the share of it SunLight is given. The
## Compatibility renderer (the browser's) draws a sun with shadows in a pass of its own, and adds it
## to the sky's light after both are in sRGB, where the two come to several times their sum: the
## day's ground went past white and was cut off there. So there the sun gets only what makes the sum
## right. Everywhere else the share is 1.
var sun_energy := 0.0
var sun_share := 1.0
var environment: Environment
var _world_env: WorldEnvironment
var sky_material: OvercastSky

## The maps are lit by their lightmaps, the terrain and models by Godot's sun and sky. For the
## maps to dim as the rest does, a white patch facing up is lit Godot's way off screen, in a world
## of its own with a copy of the sun and this sky: its light over noon's is the maps' light. A step
## a frame, as each reading is drawn the frame before.
var _probe: SubViewport
var _probe_sun: DirectionalLight3D
var _probe_env: Environment
var _probe_stage := _Probe.NOON
var _probe_wait := 0.0
var _noon_light := Color(0, 0, 0)
var _lit := Color(0, 0, 0)
var _hours := 0.0
## The maps' light, as last read (_sky_to, _sun_to) and as it is on its way there.
var _sky_to := Color(0, 0, 0)
var _sun_to := Color(0, 0, 0)
var _sky_now := Color(0, 0, 0)
var _sun_now := Color(0, 0, 0)
var _light_read := false


func _ready() -> void:
	add_to_group("sky")
	OvercastClouds.set_volumetric(true)
	_setup_sky()
	_update_sky()
	if not Engine.is_editor_hint():
		# Cloud shadows on the level's StandardMaterial3Ds, and on whatever spawns into it later.
		OvercastMaterials.watch(get_parent())
		# Nothing is drawn headless: the sky's own reckoning stands there.
		if DisplayServer.get_name() != "headless":
			_make_probe()


func _process(delta: float) -> void:
	if Engine.is_editor_hint():
		return

	_tint_fog()
	if _in_srgb():
		_glow_at_twilight()
	if Quality.full_lighting() and _world_env and sky_material:
		Lighting.set_night(_world_env, sky_material.night)
	if _probe:
		_step_probe(delta)
		_ease_map_light(delta)
		if _light_read and _in_srgb():
			sun_share = _share_of_sun()

	# The clock waits while the probe holds the sky at noon, or it would turn it straight back.
	if auto_cycle and day_length_seconds > 0 and _probe_stage not in [_Probe.NOON_AGAIN, _Probe.NOON_READ]:
		time_of_day += delta / day_length_seconds
		if time_of_day >= 1.0:
			time_of_day -= 1.0


func _setup_sky() -> void:
	# Find or create DirectionalLight3D for sun
	sun_light = _find_or_create_child("SunLight", DirectionalLight3D)
	sun_light.shadow_enabled = true
	sun_energy = sun_light.light_energy
	sun_light.directional_shadow_max_distance = 100.0
	sun_light.directional_shadow_split_1 = 0.1
	sun_light.directional_shadow_split_2 = 0.2
	sun_light.directional_shadow_split_3 = 0.5
	sun_light.shadow_bias = 0.1
	if Quality.low():
		# Each cascade draws the scene again into the shadow map: two, over a shorter reach.
		sun_light.directional_shadow_mode = DirectionalLight3D.SHADOW_PARALLEL_2_SPLITS
		sun_light.directional_shadow_max_distance = 50.0
		sun_light.directional_shadow_split_1 = 0.25
		RenderingServer.directional_shadow_atlas_set_size(2048, true)
		RenderingServer.directional_soft_shadow_filter_set_quality(RenderingServer.SHADOW_QUALITY_SOFT_VERY_LOW)
		RenderingServer.positional_soft_shadow_filter_set_quality(RenderingServer.SHADOW_QUALITY_SOFT_VERY_LOW)
	elif _in_srgb():
		# Two here as well: what the other two cost pays for the smooth edges (scripts/frame_budget.gd).
		sun_light.directional_shadow_mode = DirectionalLight3D.SHADOW_PARALLEL_2_SPLITS
		sun_light.directional_shadow_split_1 = 0.2
	if not Engine.is_editor_hint() and VR.active:
		# That renderer reads every cascade at every pixel, for each of the filter's samples: up to 26
		# reads, 2 to 4 ms of a headset's 13.9. One cascade and five samples, over a map fine enough that
		# a man's shadow still meets his feet, looks the same.
		sun_light.directional_shadow_mode = DirectionalLight3D.SHADOW_ORTHOGONAL
		RenderingServer.directional_shadow_atlas_set_size(4096, true)
		RenderingServer.directional_soft_shadow_filter_set_quality(RenderingServer.SHADOW_QUALITY_SOFT_LOW)
	elif _in_srgb():
		# That renderer takes no softness from the sun's size, only from this filter: below HIGH it is
		# one sample (VERY_LOW) or five, and the shadow map's texels show as steps. It samples both
		# cascades at every pixel whether or not they blend, so blending them costs next to nothing.
		RenderingServer.directional_soft_shadow_filter_set_quality(RenderingServer.SHADOW_QUALITY_SOFT_HIGH)
		sun_light.directional_shadow_blend_splits = true
	sun_light.light_angular_distance = 1.0  # Soft sun shadows
	sun_light.sky_mode = DirectionalLight3D.SKY_MODE_LIGHT_ONLY  # Overcast draws its own sun
	# The maps (goldsrc-godot draws them on layer 2) have the sun in their lightmaps already, unless
	# the live sun takes it out (use_map_sun).
	sun_light.light_cull_mask &= ~2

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
		# In a headset, drawing them again as the player ran took a third of the frame.
		"cloud_detail": 0.5 if not Engine.is_editor_hint() and VR.active else 1.0,
		# And the sky's every pixel took it 8 ms: there it lays on the clouds as they are drawn ahead.
		"ahead_only": not Engine.is_editor_hint() and VR.active,
		# Off Shetland, where a moderate storm's northern lights stand overhead, every night. They
		# light the island too, but not on a phone: that draws them in the sky's light as well.
		"latitude": 60.2,
		"longitude": -1.2,
		"aurora": 1.0,
		"aurora_kp": 4.0,
		"aurora_light": 0.0 if Quality.low() else 1.0,
		"moon_light": PLAIN_MOON_LIGHT if _in_srgb() else FULL_MOON_LIGHT,
		"night_cloud_light": 0.35 if _in_srgb() else NIGHT_CLOUDS,
	})
	_update_cloud_material()

	environment = sky_material.make_environment()
	environment.sky.radiance_size = Sky.RADIANCE_SIZE_256
	environment.ambient_light_energy = 0.6
	# A film's curve is for linear light. The Compatibility renderer hands it colours already in sRGB,
	# and it crushed the night to black and blew the day's walls out to white: there, no curve.
	environment.tonemap_mode = Environment.TONE_MAPPER_LINEAR if _in_srgb() else Environment.TONE_MAPPER_ACES
	environment.tonemap_white = 6.0  # Better highlights
	# The Compatibility renderer draws this too, over the whole screen: half of a headset's frame.
	environment.ssao_enabled = Engine.is_editor_hint() or not VR.active
	environment.glow_enabled = true
	environment.glow_intensity = 0.8
	environment.glow_bloom = 0.3
	environment.glow_blend_mode = Environment.GLOW_BLEND_MODE_SOFTLIGHT
	environment.glow_hdr_threshold = 0.8  # Lower threshold to catch sun
	# Glow blurs the whole screen several times over: too much for a phone.
	environment.glow_enabled = not Quality.low()
	# The air: distance takes on the sky's colour (_tint_fog), and near at hand a thin haze the sun
	# lights, brightest looking toward it.
	environment.fog_enabled = true
	environment.fog_mode = Environment.FOG_MODE_EXPONENTIAL
	environment.fog_density = 0.0012
	environment.fog_sky_affect = 0.0
	environment.fog_sun_scatter = 0.2
	environment.volumetric_fog_enabled = true
	environment.volumetric_fog_density = 0.003
	environment.volumetric_fog_anisotropy = 0.7
	environment.volumetric_fog_length = 120.0
	environment.volumetric_fog_sky_affect = 0.0
	environment.volumetric_fog_ambient_inject = 0.5
	# Light off the walls and ground onto what stands among them, and the island in the sea.
	environment.ssil_enabled = true
	environment.ssr_enabled = true

	if Quality.full_lighting():
		Lighting.apply(world_env, environment, true)

	world_env.environment = environment
	_world_env = world_env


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
	# The sky's share of the map's lightmaps follows the time too (shaders/goldsrc_hook.gdshaderinc):
	# by the probe once it has noon's light, by the sky's own reckoning until then and in the editor.
	if _noon_light == Color(0, 0, 0):
		_set_map_light(Color(0, 0, 0), sky_material.scene_light())

	if environment:
		var night_ambient := PLAIN_NIGHT_AMBIENT if _in_srgb() else NIGHT_AMBIENT
		environment.ambient_light_energy = lerpf(DAY_AMBIENT, night_ambient, sky_material.night)


## The fog's colour, which the sea fades into at the horizon: the sky's own there, whatever the time
## and weather. By day, where the renderer can, it is the sky behind each thing instead (aerial
## perspective); but that is a blur of the whole sky, and at night the moonlit clouds and northern
## lights in it would draw a pale band along the dark horizon. The Compatibility renderer never can.
func _tint_fog() -> void:
	if environment == null or sky_material == null:
		return
	environment.fog_light_color = sky_material.horizon_now().linear_to_srgb()
	environment.fog_aerial_perspective = 1.0 - sky_material.night


## Fades PLAIN_TWILIGHT in as SunLight, sun or moon, fades out.
func _glow_at_twilight() -> void:
	if environment == null or sun_light == null:
		return
	var gone := 1.0 - smoothstep(0.0, 0.75, sun_light.light_color.get_luminance())
	environment.ambient_light_color = PLAIN_TWILIGHT
	environment.ambient_light_sky_contribution = 1.0 - PLAIN_TWILIGHT_SHARE * gone


func _make_probe() -> void:
	_probe = SubViewport.new()
	_probe.name = "LightProbe"
	_probe.size = Vector2i(4, 4)
	_probe.own_world_3d = true
	_probe.use_hdr_2d = true  # unclamped, linear
	_probe.render_target_update_mode = SubViewport.UPDATE_DISABLED
	_probe_env = environment.duplicate()  # the same sky, so the same ambient light
	_probe_env.tonemap_mode = Environment.TONE_MAPPER_LINEAR
	_probe_env.tonemap_exposure = 1.0
	_probe_env.glow_enabled = false
	_probe_env.ssao_enabled = false
	_probe_env.ssil_enabled = false
	_probe_env.ssr_enabled = false
	_probe_env.sdfgi_enabled = false
	_probe_env.fog_enabled = false
	_probe_env.volumetric_fog_enabled = false
	_probe_env.background_mode = Environment.BG_COLOR
	_probe_env.background_color = Color.BLACK
	var camera := Camera3D.new()
	camera.projection = Camera3D.PROJECTION_ORTHOGONAL
	camera.size = 1.0
	camera.position = Vector3(0, 1, 0)
	camera.rotation = Vector3(-PI / 2, 0, 0)
	camera.environment = _probe_env
	var patch := MeshInstance3D.new()
	var quad := PlaneMesh.new()
	quad.size = Vector2(4, 4)
	patch.mesh = quad
	# A shader and not a StandardMaterial3D, which OvercastMaterials would put the clouds' shadows on.
	var white := ShaderMaterial.new()
	white.shader = Shader.new()
	white.shader.code = "shader_type spatial;\nvoid fragment() { ALBEDO = vec3(1.0); ROUGHNESS = 1.0; SPECULAR = 0.0; }"
	patch.material_override = white
	_probe_sun = DirectionalLight3D.new()
	_probe_sun.sky_mode = DirectionalLight3D.SKY_MODE_LIGHT_ONLY
	_probe.add_child(camera)
	_probe.add_child(patch)
	_probe.add_child(_probe_sun)
	add_child(_probe)


func _step_probe(delta: float) -> void:
	match _probe_stage:
		_Probe.NOON:
			# Noon as the maps were compiled for, read once at the start: the sky turned to noon
			# for two frames (the first for its light to follow) and the sun as saved.
			_hours = sky_material.time_of_day
			sky_material.time_of_day = 12.0
			_probe_sun.global_basis = Basis.looking_at(-NOON, Vector3.FORWARD)
			_probe_sun.light_color = sun_light.light_color
			_probe_sun.light_energy = sun_energy  # it has no shadows, so it adds up right
			_probe_env.ambient_light_energy = DAY_AMBIENT
			_probe_env.ambient_light_sky_contribution = 1.0
			_draw_probe()
			_probe_stage = _Probe.NOON_AGAIN
		_Probe.NOON_AGAIN:
			_draw_probe()
			_probe_stage = _Probe.NOON_READ
		_Probe.NOON_READ:
			var noon := _read_probe()
			_noon_light = Color(maxf(noon.r, 1e-4), maxf(noon.g, 1e-4), maxf(noon.b, 1e-4), 1.0)
			sky_material.time_of_day = _hours
			# Until here the sky's light had to follow within a frame.
			if _in_srgb():
				environment.sky.process_mode = Sky.PROCESS_MODE_INCREMENTAL
			_probe_stage = _Probe.LIT
		_Probe.LIT:
			_probe_sun.global_basis = sun_light.global_basis
			_probe_sun.light_color = sun_light.light_color
			_probe_sun.light_energy = sun_energy  # it has no shadows, so it adds up right
			_probe_sun.visible = sun_light.visible
			_probe_env.ambient_light_energy = environment.ambient_light_energy
			_probe_env.ambient_light_color = environment.ambient_light_color
			_probe_env.ambient_light_sky_contribution = environment.ambient_light_sky_contribution
			_draw_probe()
			_probe_stage = _Probe.LIT_READ
		_Probe.LIT_READ:
			_lit = _read_probe()
			_probe_sun.visible = false
			_draw_probe()
			_probe_stage = _Probe.SKY_READ
		_Probe.SKY_READ:
			var sky_lit := _read_probe()
			# Apart, so the hook can shade only the sun's share under the clouds.
			_sky_to = sky_lit / _noon_light
			_sun_to = (_lit - sky_lit) / _noon_light
			var eye := 1.0 if Quality.full_lighting() else lerpf(1.0, MAP_NIGHT, sky_material.night)
			_sky_to *= eye
			_sun_to *= eye
			# Past half night it is the moon, which comes up from nothing there, so no step shows.
			if _in_srgb():
				_sun_to *= PLAIN_MAP_MOON if sky_material.night > 0.5 else PLAIN_MAP_SUN
			if not _light_read:
				_light_read = true
				_sky_now = _sky_to
				_sun_now = _sun_to
				_set_map_light(_sky_now, _sun_now)
			_probe_wait = probe_every
			_probe_stage = _Probe.IDLE
		_Probe.IDLE:
			_probe_wait -= delta
			if _probe_wait <= 0.0:
				_probe_stage = _Probe.LIT


## Most of the way to the last reading by the next, so a seldom one shows no step.
func _ease_map_light(delta: float) -> void:
	if not _light_read or (_sky_now == _sky_to and _sun_now == _sun_to):
		return
	var share := 1.0 - exp(-3.0 * delta / probe_every)
	_sky_now = _sky_now.lerp(_sky_to, share)
	_sun_now = _sun_now.lerp(_sun_to, share)
	_set_map_light(_sky_now, _sun_now)


## The share of the sun that, added to the sky's light in sRGB, comes to what the whole of it would
## added in linear, on ground of _SHARE_ALBEDO turned _SHARE_FACING to it.
func _share_of_sun() -> float:
	var sky := (_sky_now * _noon_light).get_luminance() * _SHARE_ALBEDO
	var sun := sun_light.light_color.srgb_to_linear().get_luminance() * sun_energy \
		* _SHARE_ALBEDO * _SHARE_FACING
	if sun < 1e-5:
		return 1.0
	var added := _to_srgb(sky + sun) - _to_srgb(sky)
	return clampf(_to_linear(added) / sun, 0.0, 1.0)


static func _to_srgb(v: float) -> float:
	return v * 12.92 if v < 0.0031308 else 1.055 * pow(v, 1.0 / 2.4) - 0.055


static func _to_linear(v: float) -> float:
	return v / 12.92 if v < 0.04045 else pow((v + 0.055) / 1.055, 2.4)


func _draw_probe() -> void:
	_probe.render_target_update_mode = SubViewport.UPDATE_ONCE


## The patch's light, linear. The Compatibility renderer leaves its viewports in sRGB, HDR or not.
func _read_probe() -> Color:
	var read := _probe.get_texture().get_image().get_pixel(2, 2)
	return read.srgb_to_linear() if _in_srgb() else read


static func _in_srgb() -> bool:
	return RenderingServer.get_current_rendering_method() == "gl_compatibility"


## The sky's and the sun's light on the maps, linear, as shares of noon's whole light.
func _set_map_light(sky: Color, sun: Color) -> void:
	RenderingServer.global_shader_parameter_set(&"wanderyn_sky_light", Vector3(sky.r, sky.g, sky.b))
	RenderingServer.global_shader_parameter_set(&"wanderyn_sun_light", Vector3(sun.r, sun.g, sun.b))


## The live sun (Quality.live_map_sun): the maps take their sun from SunLight, as the terrain and
## the models do, not from their lightmaps, so their shadows turn with the day and the models cast
## theirs on them. For a map whose import split out its sun's share (it has the "sun" meta).
func use_map_sun() -> void:
	if not Quality.live_map_sun() or sun_light == null:
		return
	RenderingServer.global_shader_parameter_set(&"wanderyn_live_reach",
		sun_light.directional_shadow_max_distance)
	RenderingServer.global_shader_parameter_set(&"wanderyn_live_sun", 1.0)
	if _in_srgb():
		RenderingServer.global_shader_parameter_set(&"wanderyn_live_fill", PLAIN_MAP_FILL)
	sun_light.light_cull_mask |= 2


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
