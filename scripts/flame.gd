class_name Flame
extends Node3D
## A fire: flickering particles, a warm light and the burning loop. Torches carry one; a
## wanderyn_effect entity of type 1 or 2 is one on its own. Given sprite frames, the fire is
## those instead of the particles, a few tongues with sparks rising off them.

@export var particle_count := 12
@export var particle_scale := 1.0
@export var light_range := 4.0
@export var light_energy := 1.2
@export var sprite_frames: SpriteFrames
## The middle tongue's size; the others are smaller.
@export var sprite_size := Vector2(0.8, 1.6)

const FIRE_SHADER := preload("res://shaders/fire_sprite.gdshader")
const SPRITE_FPS := 15.0
## Each tongue's offset in sprite widths, scale and frame phase.
const TONGUES := [[Vector3(0, 0, 0), 1.0, 0], [Vector3(-0.25, 0, 0.15), 0.75, 5],
	[Vector3(0.22, 0, -0.18), 0.7, 9]]

var _light: OmniLight3D
var _tongues: Array[ShaderMaterial] = []
var _phases: Array[int] = []
var _time := 0.0


## wanderyn_effect: its type picks the size (original Firefire, Terfire2, FireHL).
func setup(ent: Dictionary) -> void:
	match int(ent.get("type", "0")):
		1:
			particle_count = 14
			particle_scale = 1.2
			light_range = 5.0
			light_energy = 1.5
		2:
			sprite_frames = preload("res://assets/sprites/FireHL/FireHL.tres")
			light_range = 8.0
			light_energy = 2.0
	# The original's flame sat 10 units up.
	position.y += 0.25


func _ready() -> void:
	_light = OmniLight3D.new()
	_light.light_color = Color(1.0, 0.55, 0.15)
	_light.light_energy = light_energy
	_light.omni_range = light_range
	_light.omni_attenuation = 1.2
	add_child(_light)
	if sprite_frames:
		_add_tongues()
		_add_sparks()
	else:
		_add_puffs()
	_add_sound()


func _process(delta: float) -> void:
	_time += delta
	_light.light_energy = light_energy * (0.85 + 0.1 * sin(_time * 13.0) + 0.05 * sin(_time * 29.0))
	if _tongues.is_empty():
		return
	var count := sprite_frames.get_frame_count(&"default")
	var frame := int(_time * SPRITE_FPS)
	for i in _tongues.size():
		_tongues[i].set_shader_parameter(&"frame", sprite_frames.get_frame_texture(&"default", (frame + _phases[i]) % count))


func _add_tongues() -> void:
	# Lit from the flame's middle, not down among the logs.
	_light.position.y = sprite_size.y * 0.3
	for t in TONGUES:
		var size: Vector2 = sprite_size * t[1]
		var mat := ShaderMaterial.new()
		mat.shader = FIRE_SHADER
		var quad := QuadMesh.new()
		quad.size = size
		var mi := MeshInstance3D.new()
		mi.mesh = quad
		mi.material_override = mat
		mi.cast_shadow = GeometryInstance3D.SHADOW_CASTING_SETTING_OFF
		# Rooted at the entity, below the lift, among the logs.
		mi.position = t[0] * sprite_size.x + Vector3(0, size.y * 0.5 - 0.25, 0)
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
	quad.size = Vector2(0.03, 0.03)
	var quad_mat := StandardMaterial3D.new()
	quad_mat.billboard_mode = BaseMaterial3D.BILLBOARD_ENABLED
	quad_mat.shading_mode = BaseMaterial3D.SHADING_MODE_UNSHADED
	quad_mat.blend_mode = BaseMaterial3D.BLEND_MODE_ADD
	quad_mat.vertex_color_use_as_albedo = true

	var particles := GPUParticles3D.new()
	particles.position.y = sprite_size.y * 0.3
	particles.amount = 16
	particles.lifetime = 1.4
	particles.randomness = 0.5
	particles.process_material = mat
	particles.draw_pass_1 = quad
	particles.material_override = quad_mat
	particles.cast_shadow = GeometryInstance3D.SHADOW_CASTING_SETTING_OFF
	add_child(particles)


func _add_puffs() -> void:
	var mat := ParticleProcessMaterial.new()
	mat.direction = Vector3(0, 1, 0)
	mat.spread = 15.0
	mat.initial_velocity_min = 0.15 * particle_scale
	mat.initial_velocity_max = 0.35 * particle_scale
	mat.gravity = Vector3(0, 0.5, 0)
	mat.scale_min = 0.8 * particle_scale
	mat.scale_max = 1.3 * particle_scale
	var gradient := Gradient.new()
	gradient.set_color(0, Color(1.0, 0.45, 0.05, 0.6))
	gradient.set_color(1, Color(1.0, 0.8, 0.25, 0.0))
	mat.color_ramp = GradientTexture1D.new()
	mat.color_ramp.gradient = gradient

	var quad := QuadMesh.new()
	quad.size = Vector2(0.05, 0.09) * particle_scale
	var quad_mat := StandardMaterial3D.new()
	quad_mat.billboard_mode = BaseMaterial3D.BILLBOARD_ENABLED
	quad_mat.shading_mode = BaseMaterial3D.SHADING_MODE_UNSHADED
	quad_mat.vertex_color_use_as_albedo = true
	quad_mat.transparency = BaseMaterial3D.TRANSPARENCY_ALPHA_DEPTH_PRE_PASS

	var particles := GPUParticles3D.new()
	particles.amount = particle_count
	particles.lifetime = 0.5
	particles.process_material = mat
	particles.draw_pass_1 = quad
	particles.material_override = quad_mat
	add_child(particles)


func _add_sound() -> void:
	var audio := AudioStreamPlayer3D.new()
	audio.stream = preload("res://assets/sounds/burning1.ogg")
	audio.volume_db = -18.0
	audio.max_distance = 15.0
	audio.bus = &"SFX"
	audio.autoplay = true
	add_child(audio)
