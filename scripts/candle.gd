extends Node3D
class_name Candle
## Candle with animated flame effect
## Note: Candles don't have wanderyn_effect entities, so flame is built-in

var light: OmniLight3D
var particles: GPUParticles3D
var base_energy: float = 0.8
var flicker_time: float = 0.0


func _ready() -> void:
	_create_flame()


func _create_flame() -> void:
	# Flame position - at the tip of the candle
	var flame_pos = Vector3(0, 0.34, 0)

	# Add warm point light
	light = OmniLight3D.new()
	light.position = flame_pos
	light.light_color = Color(1.0, 0.7, 0.3)
	light.light_energy = base_energy
	light.omni_range = 2.0
	light.omni_attenuation = 1.5
	light.shadow_enabled = false
	add_child(light)

	# Add flame particles
	particles = GPUParticles3D.new()
	particles.position = flame_pos
	particles.amount = 6
	particles.lifetime = 0.3
	particles.emitting = true

	var mat = ParticleProcessMaterial.new()
	mat.direction = Vector3(0, 1, 0)
	mat.spread = 8.0
	mat.initial_velocity_min = 0.1
	mat.initial_velocity_max = 0.2
	mat.gravity = Vector3(0, 0.3, 0)
	mat.scale_min = 0.8
	mat.scale_max = 1.2

	var gradient = Gradient.new()
	gradient.set_color(0, Color(1.0, 0.6, 0.1, 0.6))
	gradient.set_color(1, Color(1.0, 0.9, 0.4, 0.0))
	var gradient_tex = GradientTexture1D.new()
	gradient_tex.gradient = gradient
	mat.color_ramp = gradient_tex

	particles.process_material = mat

	var quad = QuadMesh.new()
	quad.size = Vector2(0.02, 0.04)
	particles.draw_pass_1 = quad

	var particle_mat = StandardMaterial3D.new()
	particle_mat.billboard_mode = BaseMaterial3D.BILLBOARD_ENABLED
	particle_mat.shading_mode = BaseMaterial3D.SHADING_MODE_UNSHADED
	particle_mat.vertex_color_use_as_albedo = true
	particle_mat.transparency = BaseMaterial3D.TRANSPARENCY_ALPHA_DEPTH_PRE_PASS
	particle_mat.albedo_color = Color.WHITE
	particles.material_override = particle_mat

	add_child(particles)


func _process(delta: float) -> void:
	flicker_time += delta * 15.0
	var flicker = 1.0 + sin(flicker_time) * 0.1 + sin(flicker_time * 2.3) * 0.05
	light.light_energy = base_energy * flicker
