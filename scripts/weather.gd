@tool
extends "res://addons/overcast/overcast_weather.gd"
## Overcast's rain and snow over the level. The map is loaded at runtime (LevelLoader), so the rain
## floor is baked then, not in the editor.
##
## F5 cycles clear, rain, snow and sleet; F6 jumps to where the weather is heading.

const PRESETS := [[0.0, 0.0], [0.7, 0.0], [0.5, 1.0], [0.6, 0.4]]  # rain, snow
const PRESET_NAMES := ["clear", "rain", "snow", "sleet"]

var _preset := 0


func _ready() -> void:
	super()
	if Engine.is_editor_hint():
		return
	# The map's colliders are in once physics has stepped.
	await get_tree().physics_frame
	await get_tree().physics_frame
	var t := Time.get_ticks_msec()
	bake_rain_floor()
	print("Weather: rain floor baked in %d ms" % (Time.get_ticks_msec() - t))


func _unhandled_key_input(event: InputEvent) -> void:
	if Engine.is_editor_hint() or not event.pressed or event.echo:
		return
	match event.keycode:
		KEY_F5:
			_preset = (_preset + 1) % PRESETS.size()
			rain = PRESETS[_preset][0]
			snow = PRESETS[_preset][1]
			print("Weather: ", PRESET_NAMES[_preset])
		KEY_F6:
			settle()
