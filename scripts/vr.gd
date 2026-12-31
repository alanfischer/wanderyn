extends Node
## Whether the game is in a headset (an autoload, before all others). project.godot turns OpenXR on for Android alone,
## where the headset is a Meta Quest (deploy_quest.sh). With no headset nothing here does anything.
##
## The player in a headset is scripts/vr_rig.gd, which player.gd makes; what the desktop draws over the screen is on
## scripts/vr_screen.gd's panel.

const Screen := preload("res://scripts/vr_screen.gd")

## How much of each eye's full resolution the 3D is drawn at.
const RENDER_SCALE := 1.0
const REFRESH_RATE := 72.0

var active := false
## Where the titles, credits and captions are shown; null out of a headset.
var screen: Screen = null

var _openxr = null  # an OpenXRInterface, a class the browser's Godot has not got: naming it would break this there


func _ready() -> void:
	var found := XRServer.find_interface("OpenXR")
	if found == null or not found.is_initialized():
		return
	_openxr = found
	start()
	_openxr.render_target_size_multiplier = RENDER_SCALE
	_openxr.session_begun.connect(_on_session_begun)
	get_viewport().use_xr = true
	# The headset paces the frames itself.
	DisplayServer.window_set_vsync_mode(DisplayServer.VSYNC_DISABLED)


## From here on the game is in a headset. (The test calls this itself, with trackers of its own.)
func start() -> void:
	active = true
	screen = Screen.new()
	screen.name = "Screen"
	add_child(screen)


## The physics keep step with the display, or a hand's weapon would shudder against the world.
func _on_session_begun() -> void:
	# The display takes a moment to change, and until then gives its old rate.
	var rate: float = _openxr.display_refresh_rate
	if REFRESH_RATE in _openxr.get_available_display_refresh_rates():
		_openxr.display_refresh_rate = REFRESH_RATE
		rate = REFRESH_RATE
	Engine.physics_ticks_per_second = roundi(rate) if rate > 0.0 else int(REFRESH_RATE)
	print("VR: %s, %d Hz, %s an eye" % [_openxr.get_system_info().get("XRRuntimeName", "OpenXR"),
		Engine.physics_ticks_per_second, _openxr.get_render_target_size()])
