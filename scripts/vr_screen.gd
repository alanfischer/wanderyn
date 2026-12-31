extends Node3D
## In a headset, the panel that shows what the desktop draws over the screen: the title, controls and credits screens
## and the captions. A CanvasLayer is not drawn in a headset, so theirs are put in a viewport of this one's, on a
## quad before the player's eyes. It hangs still while they look about in it, and comes round after a head that
## turns well away. A screen with a black ground blacks out the world all round, too.

const PIXELS := Vector2i(1280, 720)
const WIDTH := 2.4  # metres
const AWAY := 2.2
const LOWER := 0.12  # the panel's middle under the eye
const STRAY := deg_to_rad(28.0)  # how far the head turns from it before it follows,
const HOME := deg_to_rad(2.0)  # till it is this near again
const FOLLOW := 4.0  # of the way left, each second
const CURTAIN := 0.5  # half the black box's side: well past the near plane, and nearer than the panel

var _view := SubViewport.new()
var _panel := MeshInstance3D.new()
var _curtain := MeshInstance3D.new()
var _black := StandardMaterial3D.new()
var _ground: ColorRect = null
var _following := false
var _placed := false


func _ready() -> void:
	process_priority = 100  # after the rig has moved
	_view.size = PIXELS
	_view.transparent_bg = true
	_view.disable_3d = true
	_view.render_target_update_mode = SubViewport.UPDATE_DISABLED
	add_child(_view)

	var quad := QuadMesh.new()
	quad.size = Vector2(WIDTH, WIDTH * PIXELS.y / PIXELS.x)
	_panel.mesh = quad
	var shown := _over_all(StandardMaterial3D.new(), 101)
	shown.albedo_texture = _view.get_texture()
	_panel.material_override = shown
	_panel.visible = false
	add_child(_panel)

	var box := BoxMesh.new()
	box.size = Vector3.ONE * CURTAIN * 2.0
	_curtain.mesh = box
	_over_all(_black, 100)
	_black.cull_mode = BaseMaterial3D.CULL_DISABLED
	_black.albedo_color = Color(0, 0, 0, 0)
	_curtain.material_override = _black
	_curtain.visible = false
	add_child(_curtain)


## Drawn over everything: a wall nearer than the panel must not hide it.
func _over_all(material: StandardMaterial3D, priority: int) -> StandardMaterial3D:
	material.shading_mode = BaseMaterial3D.SHADING_MODE_UNSHADED
	material.transparency = BaseMaterial3D.TRANSPARENCY_ALPHA
	material.no_depth_test = true
	material.disable_fog = true
	material.render_priority = priority
	return material


## Puts a layer on the panel. ground: the black behind it, if it has one, which is drawn round the whole world.
func show_layer(layer: CanvasLayer, ground: ColorRect = null) -> void:
	_view.add_child(layer)
	if ground:
		_ground = ground
		ground.visible = false


func _process(delta: float) -> void:
	var dark := _ground.color.a if is_instance_valid(_ground) else 0.0
	var camera := get_viewport().get_camera_3d()
	var used := camera != null and _in_use()
	_panel.visible = used
	_curtain.visible = camera != null and dark > 0.0
	_black.albedo_color.a = dark
	_view.render_target_update_mode = SubViewport.UPDATE_ALWAYS if used else SubViewport.UPDATE_DISABLED
	if camera == null:
		return
	_curtain.global_position = camera.global_position
	if not used:
		_placed = false
		return
	_hang(camera, delta)


func _in_use() -> bool:
	for layer in _view.get_children():
		if layer is CanvasLayer and layer.visible:
			return true
	return false


func _hang(camera: Camera3D, delta: float) -> void:
	var ahead := -camera.global_basis.z
	# Looking straight up or down there is no way ahead to hang it: it stays as it was.
	if Vector2(ahead.x, ahead.z).length() > 0.3:
		var to := atan2(-ahead.x, -ahead.z)
		var off := absf(angle_difference(_panel.global_rotation.y, to))
		if not _placed:
			_panel.global_rotation = Vector3(0.0, to, 0.0)
			_placed = true
			_following = false
		elif off > STRAY:
			_following = true
		elif off < HOME:
			_following = false
		if _following:
			_panel.global_rotation.y = lerp_angle(_panel.global_rotation.y, to, 1.0 - exp(-FOLLOW * delta))
	_panel.global_position = camera.global_position - _panel.global_basis.z * AWAY + Vector3.DOWN * LOWER
