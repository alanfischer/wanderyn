extends Node3D
class_name SpriteEffect
## Billboarded, additive, frame-animated sprite effect (crossbow explosion, golem rock smoke).
## The shader and frame textures are cached in statics so spawning one never compiles a
## shader or reloads textures from disk mid-game.

const SHADER_CODE = """
shader_type spatial;
render_mode blend_add, unshaded, cull_disabled, depth_draw_opaque;

uniform sampler2D effect_texture : source_color;
uniform float brightness_scale = 1.0;
uniform float alpha_scale = 1.0;

void fragment() {
	vec4 col = texture(effect_texture, UV);
	float brightness = max(col.r, max(col.g, col.b));
	ALBEDO = col.rgb * brightness_scale;
	ALPHA = brightness * alpha_scale;
}
"""

static var _shader: Shader = null
static var _frame_cache: Dictionary = {}  # path format -> Array[Texture2D]

var _textures: Array[Texture2D] = []
var _material: ShaderMaterial = null
var _fps: float = 16.0
var _frame: int = 0
var _timer: float = 0.0


## Loads (once) the frames named by `path_format` % i for i in [1, count].
static func get_frames(path_format: String, count: int) -> Array[Texture2D]:
	if _frame_cache.has(path_format):
		return _frame_cache[path_format]
	var textures: Array[Texture2D] = []
	for i in range(1, count + 1):
		var tex = load(path_format % i) as Texture2D
		if tex:
			textures.append(tex)
	_frame_cache[path_format] = textures
	return textures


static func spawn(parent: Node, at_position: Vector3, textures: Array[Texture2D],
		size: float = 2.0, fps: float = 16.0, brightness_scale: float = 1.0,
		alpha_scale: float = 1.0) -> SpriteEffect:
	if textures.is_empty():
		return null
	if _shader == null:
		_shader = Shader.new()
		_shader.code = SHADER_CODE

	var effect = SpriteEffect.new()
	effect._textures = textures
	effect._fps = fps

	var mat = ShaderMaterial.new()
	mat.shader = _shader
	mat.set_shader_parameter("effect_texture", textures[0])
	mat.set_shader_parameter("brightness_scale", brightness_scale)
	mat.set_shader_parameter("alpha_scale", alpha_scale)
	effect._material = mat

	var quad = QuadMesh.new()
	quad.size = Vector2(size, size)
	var mesh = MeshInstance3D.new()
	mesh.mesh = quad
	mesh.material_override = mat
	effect.add_child(mesh)

	parent.add_child(effect)
	effect.global_position = at_position
	return effect


func _process(delta: float) -> void:
	# Billboard - face the camera
	var camera = get_viewport().get_camera_3d()
	if camera and not camera.global_position.is_equal_approx(global_position):
		look_at(camera.global_position, Vector3.UP)

	_timer += delta
	if _timer < 1.0 / _fps:
		return
	_timer = 0.0
	_frame += 1
	if _frame >= _textures.size():
		queue_free()
		return
	_material.set_shader_parameter("effect_texture", _textures[_frame])
