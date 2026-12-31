extends Node
## Keeps a low-quality device's frame (see scripts/quality.gd) to what it can draw. A phone's screen
## is two or three pixels to each of the page's, so its full resolution is more than its GPU can
## shade: the 3D is drawn at most MAX_HEIGHT pixels high and scaled up to the screen, while the
## touch controls and text stay sharp. Meshes with levels of detail (the terrain's tiles, the
## models) also go coarser sooner: a coarser level shows where it is off by under MESH_LOD_PIXELS.
##
## ?fps in the page's address shows the frame rate, the quality and the 3D's resolution in a corner.

const MAX_HEIGHT := 720.0
const MESH_LOD_PIXELS := 2.0

var _readout: Label


func _ready() -> void:
	if VR.active:
		# Each eye's size is the headset's (scripts/vr.gd), whose GPU smooths edges for next to nothing.
		get_tree().root.msaa_3d = Viewport.MSAA_2X
		get_tree().root.mesh_lod_threshold = MESH_LOD_PIXELS
		set_process(false)
		return
	if Quality.low():
		get_tree().root.mesh_lod_threshold = MESH_LOD_PIXELS
	elif RenderingServer.get_current_rendering_method() == "gl_compatibility":
		# The browser has none of the desktop's temporal smoothing: multisampling, the grass's and the
		# roofs' edges. Not on a phone until its frame rate there is known.
		get_tree().root.msaa_3d = Viewport.MSAA_2X
	get_tree().root.size_changed.connect(_fit)
	_fit()
	if Quality.page_param("fps") != "":
		_add_readout()
	else:
		set_process(false)


func _process(_delta: float) -> void:
	var size := Vector2(DisplayServer.window_get_size()) * get_tree().root.scaling_3d_scale
	_readout.text = "%d fps · %s · 3D %dx%d" % [Engine.get_frames_per_second(),
		"low" if Quality.low() else "high", size.x, size.y]


func _fit() -> void:
	if not Quality.low():
		return
	var size := DisplayServer.window_get_size()
	var short_side := float(mini(size.x, size.y))
	get_tree().root.scaling_3d_scale = clampf(MAX_HEIGHT / short_side, 0.25, 1.0) if short_side > 0.0 else 1.0


func _add_readout() -> void:
	var layer := CanvasLayer.new()
	layer.layer = 100
	_readout = Label.new()
	_readout.position = Vector2(8, 4)
	_readout.add_theme_color_override(&"font_color", Color(1, 1, 0.6))
	_readout.add_theme_color_override(&"font_outline_color", Color.BLACK)
	_readout.add_theme_constant_override(&"outline_size", 4)
	_readout.mouse_filter = Control.MOUSE_FILTER_IGNORE
	layer.add_child(_readout)
	add_child(layer)
