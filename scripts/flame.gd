class_name Flame
extends Node3D
## A fire: a small volume of flame rising from this node (shaders/fire.gdshader), sparks, a
## flickering warm light and the burning loop, and what a big one has charred (scripts/scorch.gd).
## Torches and candles carry one; a wanderyn_effect entity of type 1 (atop a tall torch) or 2 (a
## campfire) is one on its own.

## Whether it is drawn as the original's one to three animated sprites instead, as
## native/tools/render_sprites.gd needs it for the handhelds' sheets.
@export var sprites := false
@export var sprite_frames: SpriteFrames = preload("res://assets/sprites/torchfire/torchfire.tres")
## The middle tongue's size; the others are smaller.
@export var sprite_size := Vector2(0.22, 0.55)
@export_range(1, 3) var tongues := 1
## The volume's width at its base and height to its highest tip, metres; from sprite_size if zero.
@export var flame_size := Vector2.ZERO
## 0 a candle's one still drop, 1 a campfire's torn tongues.
@export_range(0.0, 1.0) var ragged := 0.6
@export var sparks := true
@export var sound := true
@export var light_range := 4.0
@export var light_energy := 1.2
## Metres about it that it has charred; 0 for none.
@export var scorch := 0.0
## Whether its light casts shadows: the big fires, which light what stands round them.
@export var light_shadows := false

const FIRE_SHADER := preload("res://shaders/fire.gdshader")
const Scorch := preload("res://scripts/scorch.gd")
const SPARK_SHADER := preload("res://shaders/spark.gdshader")
const SPRITE_SHADER := preload("res://shaders/fire_sprite.gdshader")
## How many times a pixel's ray looks into the flame.
const STEPS := 26
const STEPS_LOW := 10
const SPRITE_FPS := 15.0
## Each tongue's offset in sprite widths, scale and frame phase.
const TONGUES := [[Vector3(0, 0, 0), 1.0, 0], [Vector3(-0.25, 0, 0.15), 0.75, 5],
	[Vector3(0.22, 0, -0.18), 0.7, 9]]

## The noise every fire is torn by, made once.
static var _noise: Texture2D

var _light: OmniLight3D
var _tongues: Array[ShaderMaterial] = []
var _phases: Array[int] = []
var _time := 0.0


## wanderyn_effect: its type picks the fire.
func setup(ent: Dictionary) -> void:
	match int(ent.get("type", "0")):
		1:
			# Fills the tall torch's cage, from its cup.
			position.y += 0.08
			sprite_size = Vector2(0.24, 0.7)
			tongues = 2
			light_range = 5.0
			light_energy = 1.5
		2:
			sprite_frames = preload("res://assets/sprites/FireHL/FireHL.tres")
			sprite_size = Vector2(0.8, 1.6)
			tongues = 3
			light_range = 12.0
			light_energy = 5.0
			light_shadows = true
			flame_size = Vector2(0.55, 1.5)
			ragged = 1.0
			scorch = 0.95


func _ready() -> void:
	_time = randf() * 10.0
	_light = OmniLight3D.new()
	_light.light_color = Color(1.0, 0.55, 0.15)
	_light.light_energy = light_energy
	_light.omni_range = light_range
	_light.omni_attenuation = 1.2
	# A light's shadow draws the scene six times over, into a cube: not on a phone.
	_light.shadow_enabled = light_shadows and not Quality.low()
	# Lit from the flame's middle, not from among what burns.
	_light.position.y = sprite_size.y * 0.45
	add_child(_light)
	if sprites:
		_add_tongues()
	else:
		_add_flame()
		if scorch > 0.0:
			_add_scorch()
	if sparks:
		_add_sparks()
	if sound:
		_add_sound()


func _process(delta: float) -> void:
	_time += delta
	_light.light_energy = light_energy * (0.85 + 0.1 * sin(_time * 13.0) + 0.05 * sin(_time * 29.0))
	if not sprites:
		return
	var count := sprite_frames.get_frame_count(&"default")
	var frame := int(_time * SPRITE_FPS)
	for i in _tongues.size():
		_tongues[i].set_shader_parameter(&"frame", sprite_frames.get_frame_texture(&"default", (frame + _phases[i]) % count))


func _add_flame() -> void:
	var size := flame_size if flame_size != Vector2.ZERO else sprite_size * Vector2(0.65, 1.0)
	var mat := ShaderMaterial.new()
	mat.shader = FIRE_SHADER
	mat.set_shader_parameter(&"noise", _shared_noise())
	mat.set_shader_parameter(&"size", size)
	mat.set_shader_parameter(&"seed", randf())
	# A small flame climbs its own height sooner than a big one does.
	mat.set_shader_parameter(&"speed", clampf(1.1 / sqrt(size.y), 0.8, 1.6))
	mat.set_shader_parameter(&"ragged", ragged)
	mat.set_shader_parameter(&"steps", STEPS_LOW if Quality.low() else STEPS)
	var mi := MeshInstance3D.new()
	mi.mesh = QuadMesh.new()
	mi.material_override = mat
	mi.cast_shadow = GeometryInstance3D.SHADOW_CASTING_SETTING_OFF
	# The shader stands the quad to the eye: whichever way, it is within this.
	var reach := maxf(size.x, size.y) * 1.3
	mi.custom_aabb = AABB(Vector3(-reach, size.y * 0.5 - reach, -reach), Vector3.ONE * reach * 2.0)
	add_child(mi)


func _add_scorch() -> void:
	var burnt := Scorch.new()
	add_child(burnt)
	burnt.lay(get_parent(), scorch, _shared_noise())


static func _shared_noise() -> Texture2D:
	if _noise == null:
		var source := FastNoiseLite.new()
		source.noise_type = FastNoiseLite.TYPE_SIMPLEX_SMOOTH
		source.seed = 7
		source.frequency = 0.045
		source.fractal_octaves = 3
		var image := source.get_seamless_image(128, 128)
		image.generate_mipmaps()
		_noise = ImageTexture.create_from_image(image)
	return _noise


func _add_tongues() -> void:
	for t in TONGUES.slice(0, tongues):
		var size: Vector2 = sprite_size * t[1]
		var mat := ShaderMaterial.new()
		mat.shader = SPRITE_SHADER
		var quad := QuadMesh.new()
		quad.size = size
		var mi := MeshInstance3D.new()
		mi.mesh = quad
		mi.material_override = mat
		mi.cast_shadow = GeometryInstance3D.SHADOW_CASTING_SETTING_OFF
		mi.position = t[0] * sprite_size.x + Vector3(0, size.y * 0.5, 0)
		add_child(mi)
		_tongues.append(mat)
		_phases.append(t[2])


func _add_sparks() -> void:
	var mat := ParticleProcessMaterial.new()
	mat.emission_shape = ParticleProcessMaterial.EMISSION_SHAPE_SPHERE
	mat.emission_sphere_radius = sprite_size.x * 0.4
	mat.direction = Vector3(0, 1, 0)
	mat.spread = 20.0
	mat.initial_velocity_min = 0.5 * sprite_size.y
	mat.initial_velocity_max = 1.0 * sprite_size.y
	mat.gravity = Vector3.ZERO
	mat.turbulence_enabled = true
	mat.turbulence_noise_strength = 0.6
	var gradient := Gradient.new()
	gradient.set_color(0, Color(1.0, 0.8, 0.4, 1.0))
	gradient.set_color(1, Color(1.0, 0.3, 0.05, 0.0))
	mat.color_ramp = GradientTexture1D.new()
	mat.color_ramp.gradient = gradient

	var quad := QuadMesh.new()
	quad.size = Vector2.ONE * clampf(sprite_size.y * 0.02, 0.012, 0.03)
	var quad_mat := ShaderMaterial.new()
	quad_mat.shader = SPARK_SHADER

	var particles := GPUParticles3D.new()
	particles.position.y = sprite_size.y * 0.45
	particles.amount = 4 * tongues + 4
	particles.lifetime = 1.4
	particles.randomness = 0.5
	particles.process_material = mat
	particles.draw_pass_1 = quad
	particles.material_override = quad_mat
	particles.cast_shadow = GeometryInstance3D.SHADOW_CASTING_SETTING_OFF
	add_child(particles)


func _add_sound() -> void:
	var audio := AudioStreamPlayer3D.new()
	# A loop, streamed: as a web sample it is copied whole each time it starts (see AudioManager).
	audio.playback_type = AudioServer.PLAYBACK_TYPE_STREAM
	audio.stream = preload("res://assets/sounds/burning1.ogg")
	audio.volume_db = -18.0
	audio.max_distance = 15.0
	audio.bus = &"SFX"
	audio.autoplay = true
	add_child(audio)
