@tool
extends "res://addons/overcast/overcast_weather.gd"
## Overcast's rain and snow over the level. The map is loaded at runtime (LevelLoader), so the rain
## floor is baked then, not in the editor.
##
## F5 cycles clear, rain, a freeze (the wet ground ices over), snow and sleet; F6 jumps to where the weather is heading.

const LevelBake := preload("res://scripts/level_bake.gd")
const PRESETS := [[0.0, 10.0], [0.7, 10.0], [0.0, -5.0], [0.5, -5.0], [0.6, 1.0]]  # rain, °C
const PRESET_NAMES := ["clear", "rain", "freeze", "snow", "sleet"]
## Exposure with the ground under snow, as an eye or a camera stops down for it: the scene is lit
## for grass, and snow in the sun would be white all over.
const SNOW_EXPOSURE := 0.7

var _preset := 0
## Metres the wind has carried the air, for the grass's gusts to roll across the field with it.
var _carried := Vector2.ZERO


func _ready() -> void:
	super()
	if Engine.is_editor_hint():
		return
	var bake := LevelBake.of(self)
	if bake:
		rain_floor = bake.rain_floor
		return
	# The map's colliders are in once physics has stepped.
	await get_tree().physics_frame
	await get_tree().physics_frame
	var t := Time.get_ticks_msec()
	bake_rain_floor()
	print("Weather: rain floor baked in %d ms" % (Time.get_ticks_msec() - t))


func _process(delta: float) -> void:
	super(delta)
	if not Engine.is_editor_hint():
		_carried = (_carried + Vector2(wind_now.x, wind_now.z) * delta).posmod(4096.0)
		RenderingServer.global_shader_parameter_set(&"wanderyn_wind", wind_now)
		RenderingServer.global_shader_parameter_set(&"wanderyn_wind_carried", _carried)
	var env := get_world_3d().environment if is_inside_tree() else null
	if env and not Engine.is_editor_hint():
		env.tonemap_exposure = lerpf(1.0, SNOW_EXPOSURE, ground.snow_cover)


## The sun as Overcast has it, less what the renderer would add twice over (sky.gd's sun_share).
func _drive_sun(drawn: OvercastSky) -> void:
	super(drawn)
	var sky := sun.get_parent()
	if Engine.is_editor_hint() or not &"sun_share" in sky:
		return
	sky.sun_energy = sun.light_energy
	sun.light_energy *= sky.sun_share
	_note_sun()  # its own doing, not a change from outside


func _unhandled_key_input(event: InputEvent) -> void:
	if Engine.is_editor_hint() or not event.pressed or event.echo:
		return
	match event.keycode:
		KEY_F5:
			_preset = (_preset + 1) % PRESETS.size()
			rain = PRESETS[_preset][0]
			temperature = PRESETS[_preset][1]
			print("Weather: ", PRESET_NAMES[_preset])
		KEY_F6:
			settle()
