class_name PortalSprite
extends Node3D
## The portal's animated swirl (wanderyn_effect type 3): seven frames at 10 fps on a quad that
## faces the camera. StoryManager turns it on and off.

const FRAMES := 7
const FPS := 10.0

var _textures: Array[Texture2D] = []
var _frame := 0
var _timer := 0.0

@onready var _material := ($PortalMesh as MeshInstance3D).material_override as ShaderMaterial


## Hangs above the entity, at the middle of the portal's arch.
func setup(_ent: Dictionary) -> void:
	position.y += 1.8


func _ready() -> void:
	for i in range(1, FRAMES + 1):
		_textures.append(load("res://assets/sprites/Portal/portal10%d_low.bmp" % i))
	_material.set_shader_parameter("portal_texture", _textures[0])


func _process(delta: float) -> void:
	var camera := get_viewport().get_camera_3d()
	if camera:
		look_at(camera.global_position, Vector3.UP)
	_timer += delta
	if _timer >= 1.0 / FPS:
		_timer = 0.0
		_frame = (_frame + 1) % _textures.size()
		_material.set_shader_parameter("portal_texture", _textures[_frame])
