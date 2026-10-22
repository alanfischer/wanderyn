extends Creature
class_name Golem
## Golem Boss Enemy
##
## Large enemy that throws rocks at the player. 40 HP, roars when spotting target,
## then alternates between walking and throwing.

signal rock_thrown(rock: Node3D)

enum State { STAND, ROAR, WALK, THROW, DIE }

const ATTACK_RANGE: float = 10.0  # Distance to throw rocks
const SPOT_RANGE: float = 10.0   # Distance to spot player and roar
const WALK_SPEED_GOLEM: float = 1.75  # 14 units/sec * 0.125 scale

var current_state: State = State.STAND
var has_spotted_target: bool = false
var throw_cooldown: float = 0.0
var rock_scene: PackedScene = null
var _anim_started: bool = false
var _throw_time: float = 0.0
var _rock_thrown: bool = false


func _ready() -> void:
	super._ready()
	walk_speed = WALK_SPEED_GOLEM
	run_speed = WALK_SPEED_GOLEM
	health = 40.0
	target_distance = ATTACK_RANGE

	# Preload rock model
	rock_scene = load("res://assets/models/Rocks/rocka.glb") as PackedScene


func _setup_collision() -> void:
	# Golem is much taller than regular creatures
	if not has_node("CollisionShape3D"):
		var collision = CollisionShape3D.new()
		var capsule = CapsuleShape3D.new()
		capsule.radius = 0.4
		capsule.height = 4.0  # Tall hitbox for better hit detection
		collision.shape = capsule
		collision.position.y = 2.0  # Center the capsule
		add_child(collision)

	collision_layer = 2  # NPC layer
	collision_mask = 3   # Collide with world (1) and other characters (2)


func _think(delta: float) -> void:
	if is_dead:
		return

	if throw_cooldown > 0:
		throw_cooldown -= delta

	if target == null:
		target = find_player()

	match current_state:
		State.STAND:
			_stand_behavior(delta)
		State.ROAR:
			_roar_behavior(delta)
		State.WALK:
			_walk_behavior(delta)
		State.THROW:
			_throw_behavior(delta)
		State.DIE:
			pass


func _stand_behavior(_delta: float) -> void:
	velocity.x = 0
	velocity.z = 0

	play_animation("stand")

	# Search for target
	if target and not has_spotted_target:
		var dist = get_distance_to_target()
		if dist < SPOT_RANGE:
			has_spotted_target = true
			_change_state(State.ROAR)
			_play_roar_sound()


func _roar_behavior(_delta: float) -> void:
	velocity.x = 0
	velocity.z = 0

	face_target(_delta)

	# Start animation only once
	if not _anim_started:
		_anim_started = true
		if animation_player and animation_player.has_animation("roar"):
			var anim = animation_player.get_animation("roar")
			if anim:
				anim.loop_mode = Animation.LOOP_NONE
			animation_player.stop()
			animation_player.play("roar")

	# Check if roar animation finished
	if animation_player == null:
		_change_state(State.WALK)
		return

	if not animation_player.is_playing():
		_change_state(State.WALK)


func _walk_behavior(delta: float) -> void:
	if target == null:
		_change_state(State.STAND)
		return

	var dist = get_distance_to_target()

	# If close enough to throw
	if dist < ATTACK_RANGE:
		if throw_cooldown <= 0:
			# Ready to throw
			_change_state(State.THROW)
		else:
			# In range but on cooldown - stand and wait, don't walk closer
			velocity.x = 0
			velocity.z = 0
			face_target(delta)
			play_animation("stand")
		return

	# Too far - walk toward target
	face_target(delta)

	var direction = (target.global_position - global_position).normalized()
	direction.y = 0

	velocity.x = direction.x * walk_speed
	velocity.z = direction.z * walk_speed

	play_animation("walk")


func _throw_behavior(delta: float) -> void:
	velocity.x = 0
	velocity.z = 0

	face_target(delta)

	# Start animation only once
	if not _anim_started:
		_anim_started = true
		_throw_time = 0.0
		_rock_thrown = false
		if animation_player and animation_player.has_animation("throw"):
			var anim = animation_player.get_animation("throw")
			if anim:
				anim.loop_mode = Animation.LOOP_NONE
			animation_player.stop()
			animation_player.play("throw")

	# Track time and spawn rock at 0.7 seconds (original timing)
	_throw_time += delta
	if not _rock_thrown and _throw_time >= 0.7:
		_rock_thrown = true
		_spawn_rock()
		throw_cooldown = 2.0  # Cooldown between throws

	# Check if throw animation finished
	if animation_player and not animation_player.is_playing():
		_change_state(State.WALK)


func _change_state(new_state: State) -> void:
	current_state = new_state
	_anim_started = false
	_throw_time = 0.0
	_rock_thrown = false


func _spawn_rock() -> void:
	if rock_scene == null or target == null:
		return

	var rock = RigidBody3D.new()
	rock.collision_layer = 4  # Projectile layer
	rock.collision_mask = 1 | 2  # World and characters
	rock.gravity_scale = 0.0  # Flies straight
	rock.linear_damp = 0.0
	rock.contact_monitor = true
	rock.max_contacts_reported = 1

	# Add model - rocks are smaller than other objects
	var model = rock_scene.instantiate()
	model.scale = Vector3(0.01, 0.01, 0.01)
	model.rotation.x = deg_to_rad(-90)
	rock.add_child(model)

	# Add collision shape
	var collision = CollisionShape3D.new()
	var sphere = SphereShape3D.new()
	sphere.radius = 0.1
	collision.shape = sphere
	rock.add_child(collision)

	# Position rock at golem's hand - original: Vector3(-20, 0, 30) in Z-up
	# Converted to Y-up: X=-20*0.025=-0.5 (left), Y=30*0.025=0.75 (up from model origin)
	# But golem is tall (3 units) and hand is raised during throw, so Y needs to be ~2.5
	# Also add forward offset since hand extends during throw animation
	var hand_offset = global_transform.basis * Vector3(-0.5, 2.5, -1.0)
	var spawn_pos = global_position + hand_offset

	# Calculate direction toward player from golem center (not hand offset) to avoid systematic miss
	var aim_origin = global_position + Vector3(0, 2.5, 0)
	var target_pos = target.global_position + Vector3(0, 0.5, 0)
	var direction = (target_pos - aim_origin).normalized()
	rock.linear_velocity = direction * 25.0  # 200 units/sec * 0.125 scale

	# Add to scene tree (global_position needs the node inside the tree)
	get_tree().root.add_child(rock)
	rock.global_position = spawn_pos

	# Play throw sound
	_play_throw_sound()

	# Connect collision signal
	rock.body_entered.connect(_on_rock_hit.bind(rock))

	# Auto-destroy after 5 seconds. Connecting to the rock's own method (not a lambda
	# capturing it) lets Godot drop the connection if a hit already freed the rock.
	get_tree().create_timer(5.0).timeout.connect(rock.queue_free)

	rock_thrown.emit(rock)


func _on_rock_hit(body: Node, rock: RigidBody3D) -> void:
	if body == self:
		return

	var impact_pos = rock.global_position

	# Deal damage if it hit the player
	if body.is_in_group("player") and body.has_method("take_damage"):
		body.take_damage(5.0, self)  # Rock does 5 damage

	# Play impact sound
	_play_rock_impact_sound(impact_pos)

	# Spawn smoke effect (original: SmokeBallHL, 16fps, scale 80, additive)
	_spawn_smoke_effect(impact_pos)

	# Destroy rock
	rock.queue_free()


func _play_roar_sound() -> void:
	var stream = load("res://assets/sounds/golem_roar.ogg") as AudioStream
	if stream:
		_play_sound_3d(stream, 6.0)


func _play_throw_sound() -> void:
	var stream = load("res://assets/sounds/mortar.ogg") as AudioStream
	if stream:
		_play_sound_3d(stream, 3.0)


func _play_rock_impact_sound(at_position: Vector3) -> void:
	var stream = load("res://assets/sounds/mortarhit.ogg") as AudioStream
	if stream:
		var audio = AudioStreamPlayer3D.new()
		audio.stream = stream
		audio.volume_db = 6.0
		audio.max_distance = 30.0
		audio.bus = "SFX"
		get_tree().root.add_child(audio)
		audio.global_position = at_position
		audio.play()
		audio.finished.connect(func(): audio.queue_free())


func _spawn_smoke_effect(at_position: Vector3) -> void:
	# Load smoke sprite frames (SmokeBallHL: smokeBall1001 through 1013)
	var textures: Array[Texture2D] = []
	for i in range(1, 14):  # 13 frames
		var path = "res://assets/sprites/SmokeBallHL/smokeBall1%03d.BMP" % i
		var tex = load(path) as Texture2D
		if tex:
			textures.append(tex)

	if textures.is_empty():
		return

	# Create effect node
	var effect_node = Node3D.new()

	# Create MeshInstance3D with QuadMesh
	var smoke_mesh = MeshInstance3D.new()
	smoke_mesh.name = "SmokeMesh"

	var quad = QuadMesh.new()
	quad.size = Vector2(2.0, 2.0)  # Original scale 80 * 0.025 = 2.0
	smoke_mesh.mesh = quad

	# Create shader material with additive blending
	var shader_code = """
shader_type spatial;
render_mode blend_add, unshaded, cull_disabled, depth_draw_opaque;

uniform sampler2D effect_texture : source_color;

void fragment() {
	vec4 col = texture(effect_texture, UV);
	float brightness = max(col.r, max(col.g, col.b));
	ALBEDO = col.rgb * 1.2;
	ALPHA = brightness * 0.8;
}
"""
	var shader = Shader.new()
	shader.code = shader_code
	var mat = ShaderMaterial.new()
	mat.shader = shader
	mat.set_shader_parameter("effect_texture", textures[0])
	smoke_mesh.material_override = mat

	# Store animation data
	smoke_mesh.set_meta("effect_textures", textures)
	smoke_mesh.set_meta("effect_frame", 0)
	smoke_mesh.set_meta("effect_timer", 0.0)
	smoke_mesh.set_meta("effect_fps", 16.0)

	effect_node.add_child(smoke_mesh)

	# Add script for animation and billboarding
	var script_code = """
extends Node3D

var finished: bool = false

func _process(delta: float) -> void:
	if finished:
		return

	# Billboard - face the camera
	var camera = get_viewport().get_camera_3d()
	if camera:
		look_at(camera.global_position, Vector3.UP)

	# Animate texture
	var mesh = $SmokeMesh as MeshInstance3D
	if mesh == null:
		return

	var textures = mesh.get_meta("effect_textures") as Array
	if textures.is_empty():
		return

	var timer = mesh.get_meta("effect_timer") + delta
	var fps = mesh.get_meta("effect_fps")
	var frame = mesh.get_meta("effect_frame")

	if timer >= 1.0 / fps:
		timer = 0.0
		frame += 1
		if frame >= textures.size():
			# Animation complete - remove effect
			finished = true
			queue_free()
			return
		mesh.set_meta("effect_frame", frame)
		var mat = mesh.material_override as ShaderMaterial
		if mat:
			mat.set_shader_parameter("effect_texture", textures[frame])

	mesh.set_meta("effect_timer", timer)
"""
	var script = GDScript.new()
	script.source_code = script_code
	script.reload()
	effect_node.set_script(script)

	get_tree().root.add_child(effect_node)
	effect_node.global_position = at_position


func _play_sound_3d(stream: AudioStream, volume: float = 0.0) -> void:
	var audio = AudioStreamPlayer3D.new()
	audio.stream = stream
	audio.volume_db = volume
	audio.max_distance = 30.0
	audio.bus = "SFX"
	add_child(audio)
	audio.play()
	audio.finished.connect(func(): audio.queue_free())


func take_damage(amount: float, attacker: Node3D = null) -> void:
	if is_dead:
		return

	# Immune until roar finishes
	if not has_spotted_target or current_state == State.ROAR:
		return

	super.take_damage(amount, attacker)

	# Play pain sound
	if health > 0:
		var sound_num = randi_range(1, 5)
		var stream = load("res://assets/sounds/monster_pain%d.ogg" % sound_num) as AudioStream
		if stream:
			_play_sound_3d(stream, 0.0)


func die() -> void:
	if is_dead:
		return

	is_dead = true
	velocity = Vector3.ZERO
	_change_state(State.DIE)

	# Disable collision so player can walk through
	collision_layer = 0
	collision_mask = 0

	# Play death sound
	var stream = load("res://assets/sounds/biggun3.ogg") as AudioStream
	if stream:
		_play_sound_3d(stream, 0.0)

	# Play death animation - golem stays visible (doesn't disappear like other creatures)
	if animation_player and animation_player.has_animation("die"):
		var anim = animation_player.get_animation("die")
		if anim:
			anim.loop_mode = Animation.LOOP_NONE
		animation_player.stop()
		animation_player.play("die")


func is_attacking() -> bool:
	return current_state == State.THROW
