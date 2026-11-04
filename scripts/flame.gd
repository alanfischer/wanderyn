class_name Flame
extends Node3D
## A fire: flickering particles, a warm light and the burning loop. Torches carry one; a
## wanderyn_effect entity of type 1 or 2 is one on its own.

@export var particle_count := 12
@export var particle_scale := 1.0
@export var light_range := 4.0
@export var light_energy := 1.2


## wanderyn_effect: its type picks the size (original Firefire, Terfire2, FireHL).
func setup(ent: Dictionary) -> void:
	match int(ent.get("type", "0")):
		1:
			particle_count = 14
			particle_scale = 1.2
			light_range = 5.0
			light_energy = 1.5
		2:
			particle_count = 20
			particle_scale = 2.0
			light_range = 8.0
			light_energy = 2.0
	# The original's flame sat 10 units up.
	position.y += 0.25


func _ready() -> void:
	var light := OmniLight3D.new()
	light.light_color = Color(1.0, 0.55, 0.15)
	light.light_energy = light_energy
	light.omni_range = light_range
	light.omni_attenuation = 1.2
	add_child(light)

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

	var audio := AudioStreamPlayer3D.new()
	audio.stream = preload("res://assets/sounds/burning1.ogg")
	audio.volume_db = -18.0
	audio.max_distance = 15.0
	audio.bus = &"SFX"
	audio.autoplay = true
	add_child(audio)
