extends Creature
class_name Darkling
## Darkling monster - hostile creatures that attack the player
##
## Darklings spawn from meteors (if spawn_as_meteor=true), crash into the ground
## rolling, then stand up and attack the player.

enum State { SPAWN, WAIT, ROLL, ROLL_TO_STAND, IDLE, CHASE, ATTACK, JUMP, DEAD }

@export_group("Darkling")
@export var attack_range: float = 1.5  # ~60 units * 0.025 scale
@export var jump_range_min: float = 1.5  # 60 units scaled
@export var jump_range_max: float = 1.75  # 70 units scaled
@export var detection_range: float = 5.5  # C++ 200 units * 0.025 = 5.0, with small buffer
@export var spawn_as_meteor: bool = true  # If true, spawn from sky as meteor
@export var initial_target_name: String = ""  # Name of initial target (Bob, Jeff, Fred, or Player)
@export var skin_index: int = -1  # -1 = random, 0-2 = specific skin (from entity "body" property)

const ROLL_SPEED: float = 20.0  # Meteor roll speed (units/sec)
const SPAWN_OFFSET: Vector3 = Vector3(5.0, 10.0, 0.0)  # Offset when spawning (horizontal, up)

var current_state: State = State.SPAWN
var meteor_effect: MeshInstance3D = null
var rumble_audio: AudioStreamPlayer3D = null
var spawn_position: Vector3 = Vector3.ZERO  # Original spawn position
var act_normal: bool = false  # Whether to use normal AI behavior
var roll_time: float = 0.0  # Time spent rolling (for timeout)
var has_landed: bool = false  # True after meteor roll completes - never roll again
var jump_started: bool = false
var was_in_air: bool = false
var attack_started: bool = false
var attack_hit: bool = false


func _ready() -> void:
	super._ready()
	walk_speed = 1.75  # 14 units/sec * 0.125 scale
	health = 2.0
	target_distance = 1.5

	# Randomize skin (original: setMaterialSkin(randomInt(0, getNumMaterialSkins())))
	_apply_random_skin()

	# Store original spawn position
	spawn_position = global_position

	# Start in appropriate state
	if spawn_as_meteor:
		change_state(State.SPAWN)
	else:
		change_state(State.IDLE)
		act_normal = true


func _apply_random_skin() -> void:
	# Darkling has 3 coordinated skins (body + head matched by index)
	# Original: all island darklings used body=1 in level data
	var skin_map = {
		"darkbody": [
			"res://assets/models/Darkling/darkbody1.bmp",
			"res://assets/models/Darkling/darkbody2.bmp",
			"res://assets/models/Darkling/darkbody3.bmp"
		],
		"darklinghead": [
			"res://assets/models/Darkling/darklinghead1.bmp",
			"res://assets/models/Darkling/darklinghead2.bmp",
			"res://assets/models/Darkling/darklinghead3.bmp"
		]
	}
	if skin_index >= 0:
		apply_skin(skin_map, skin_index)
	else:
		randomize_skin(skin_map, 3)  # 3 total skins


func _think(delta: float) -> void:
	if is_dead:
		return

	# Clear target if it's dead (matches original behavior)
	if target and is_instance_valid(target):
		if target.has_method("is_dead") and target.is_dead:
			target = null
		elif target is Creature and target.is_dead:
			target = null

	# If no valid target after landing, fall back to Player (matches original)
	if act_normal and (target == null or not is_instance_valid(target)):
		target = find_player()

	match current_state:
		State.SPAWN:
			_spawn_behavior()
		State.WAIT:
			_wait_behavior()
		State.ROLL:
			_roll_behavior(delta)
		State.ROLL_TO_STAND:
			_roll_to_stand_behavior(delta)
		State.IDLE:
			_idle_behavior(delta)
		State.CHASE:
			_chase_behavior(delta)
		State.ATTACK:
			_attack_behavior(delta)
		State.JUMP:
			_jump_behavior(delta)


func _spawn_behavior() -> void:
	# Initial spawn state - hide and wait
	change_state(State.WAIT)


func _wait_behavior() -> void:
	# Darkling is hidden, waiting for target to approach
	velocity = Vector3.ZERO

	# Hide the mesh while waiting
	if mesh_instance and mesh_instance.visible:
		mesh_instance.visible = false

	# Disable collision while waiting
	collision_layer = 0
	collision_mask = 0

	# Clear target if it's no longer valid
	if target and not is_instance_valid(target):
		target = null

	# Always try to find the named target first (it may not be registered yet on first call)
	if not initial_target_name.is_empty():
		var named_target = _find_target_by_name(initial_target_name)
		if named_target:
			target = named_target

	# Fall back to closest target only if no named target specified or named target died
	if target == null:
		target = _find_closest_target()

	# Wait for target to get close (XZ distance only)
	if target and is_instance_valid(target):
		var diff = target.global_position - spawn_position
		var dist = Vector2(diff.x, diff.z).length()
		if dist < detection_range:
			_start_meteor_roll()


func _find_target_by_name(target_name: String) -> Node3D:
	if target_name == "Player":
		return find_player()

	# Try to find soldier through StoryManager
	if StoryManager and StoryManager.soldiers.has(target_name):
		var soldier = StoryManager.soldiers[target_name]
		if is_instance_valid(soldier):
			return soldier

	return null


func _find_closest_target() -> Node3D:
	var closest: Node3D = null
	var closest_dist: float = INF

	# Check player (horizontal distance only)
	var player = find_player()
	if player and is_instance_valid(player):
		var diff = player.global_position - global_position
		var dist = Vector2(diff.x, diff.z).length()
		if dist < closest_dist:
			closest = player
			closest_dist = dist

	# Check soldiers (horizontal distance only)
	if StoryManager:
		for soldier_name in StoryManager.soldiers:
			var soldier = StoryManager.soldiers[soldier_name]
			if soldier and is_instance_valid(soldier) and not soldier.is_dead:
				var diff = soldier.global_position - global_position
				var dist = Vector2(diff.x, diff.z).length()
				if dist < closest_dist:
					closest = soldier
					closest_dist = dist

	return closest


func _start_meteor_roll() -> void:
	# Never roll again after landing
	if has_landed:
		change_state(State.CHASE)
		return

	# Show the mesh
	if mesh_instance:
		mesh_instance.visible = true

	# Enable collision
	collision_layer = 2  # NPC layer
	collision_mask = 3   # World (1) and characters (2)

	# Teleport to spawn position offset (up and to the side)
	var offset_dir = Vector3(randf_range(-1, 1), 0, randf_range(-1, 1)).normalized()
	global_position = spawn_position + Vector3(offset_dir.x * SPAWN_OFFSET.x, SPAWN_OFFSET.y, offset_dir.z * SPAWN_OFFSET.x)

	# Create meteor effect
	_create_meteor_effect()

	# Start rumble sound
	_start_rumble_sound()

	# Disable gravity during roll
	gravity_multiplier = 0.0

	# Reset roll timer
	roll_time = 0.0

	change_state(State.ROLL)


func _create_meteor_effect() -> void:
	# Load meteor model
	var meteor_scene = load("res://assets/models/Meteor/meteor.glb") as PackedScene
	if meteor_scene:
		meteor_effect = meteor_scene.instantiate() as MeshInstance3D
		if meteor_effect:
			meteor_effect.scale = Vector3(0.025, 0.025, 0.025)
			# Make it semi-transparent
			meteor_effect.transparency = 0.4
			add_child(meteor_effect)


func _start_rumble_sound() -> void:
	rumble_audio = AudioStreamPlayer3D.new()
	var stream = load("res://assets/sounds/rocketrumble1.ogg") as AudioStream
	if stream:
		rumble_audio.stream = stream
		rumble_audio.volume_db = 6.0
		rumble_audio.max_distance = 30.0
		rumble_audio.bus = "SFX"
		add_child(rumble_audio)
		rumble_audio.play()
		# Loop the rumble
		rumble_audio.finished.connect(func():
			if rumble_audio and is_instance_valid(rumble_audio):
				rumble_audio.play()
		)


func _roll_behavior(delta: float) -> void:
	# Track roll time
	roll_time += delta

	# Roll toward target at high speed
	if target == null:
		_on_roll_impact()
		return

	# Calculate direction to target
	var dir = (target.global_position - global_position).normalized()
	# Ensure we're moving downward
	if dir.y > -0.3:
		dir.y = -0.3
		dir = dir.normalized()

	# Use reasonable velocity (not too fast to avoid tunneling)
	velocity = dir * ROLL_SPEED

	play_animation("roll")

	# Check for any collision and deal damage to entities
	var has_collision = is_on_floor() or is_on_wall() or get_slide_collision_count() > 0

	if has_collision:
		# Deal damage to player or soldiers we collided with during roll
		for i in get_slide_collision_count():
			var collision = get_slide_collision(i)
			var collider = collision.get_collider()
			if collider and (collider.is_in_group("player") or collider is Soldier):
				if collider.has_method("take_damage"):
					collider.take_damage(1.0, self)
		_on_roll_impact()
		return

	# Backup: Check if we've dropped below spawn height
	if global_position.y <= spawn_position.y + 0.5:
		_on_roll_impact()
		return

	# Timeout - if rolling for more than 3 seconds, force impact
	if roll_time > 3.0:
		_on_roll_impact()
		return


func _on_roll_impact() -> void:
	# Play impact sound
	var impact_audio = AudioStreamPlayer3D.new()
	var stream = load("res://assets/sounds/mortarhit.ogg") as AudioStream
	if stream:
		impact_audio.stream = stream
		impact_audio.volume_db = 6.0
		impact_audio.max_distance = 30.0
		impact_audio.bus = "SFX"
		add_child(impact_audio)
		impact_audio.play()
		impact_audio.finished.connect(func(): impact_audio.queue_free())

	# Remove meteor effect
	if meteor_effect:
		meteor_effect.queue_free()
		meteor_effect = null

	# Stop rumble sound
	if rumble_audio:
		rumble_audio.stop()
		rumble_audio.queue_free()
		rumble_audio = null

	# Re-enable gravity
	gravity_multiplier = 1.5

	# Bounce back slightly from impact
	var bounce_dir = -velocity.normalized()
	bounce_dir.y = 0
	velocity = bounce_dir * 2.0

	# Reset timer for roll_to_stand timeout
	roll_time = 0.0

	change_state(State.ROLL_TO_STAND)


func _roll_to_stand_behavior(_delta: float) -> void:
	# Check if animation finished FIRST (before potentially restarting it)
	if animation_player and not animation_player.is_playing():
		has_landed = true
		act_normal = true
		change_state(State.CHASE)
		return

	# Play roll to stand animation (only start it once)
	if animation_player and animation_player.current_animation != "rollToStand":
		animation_player.play("rollToStand")


func _can_see_target() -> bool:
	if target == null or not is_instance_valid(target):
		return false

	var space_state = get_world_3d().direct_space_state
	var from = global_position + Vector3(0, 0.5, 0)  # Eye height
	var to = target.global_position + Vector3(0, 0.5, 0)

	var query = PhysicsRayQueryParameters3D.create(from, to)
	query.collision_mask = 1  # World geometry only
	query.exclude = [get_rid()]

	var result = space_state.intersect_ray(query)
	return result.is_empty()  # No collision = can see target


func _idle_behavior(delta: float) -> void:
	velocity.x = 0
	velocity.z = 0

	play_animation("idle")

	if target == null:
		return

	var dist = get_distance_to_target()

	# Face target
	face_target(delta)

	# Original: activate if within 80 units (2.0 scaled) OR have line of sight
	if dist < 2.0 or _can_see_target() or act_normal:
		act_normal = true
		change_state(State.CHASE)


func _chase_behavior(delta: float) -> void:
	if target == null:
		change_state(State.IDLE)
		return

	var dist = get_distance_to_target()
	face_target(delta)

	# Go back to idle if target is far and not visible
	if dist > detection_range and not _can_see_target():
		act_normal = false
		change_state(State.IDLE)
		return

	# Attack if very close
	if dist < attack_range:
		change_state(State.ATTACK)
		return

	# Jump attack if in jump range
	if dist >= jump_range_min and dist < jump_range_max:
		change_state(State.JUMP)
		return

	# Walk toward target (horizontal only)
	var direction = target.global_position - global_position
	direction.y = 0
	if direction.length() > 0.01:
		direction = direction.normalized()
	velocity.x = direction.x * walk_speed
	velocity.z = direction.z * walk_speed

	play_animation("walk")


func _attack_behavior(_delta: float) -> void:
	velocity.x = 0
	velocity.z = 0

	# Start attack animation (only once)
	if not attack_started:
		attack_started = true
		attack_hit = false
		if animation_player:
			animation_player.play("attack1")
		_play_attack_sound()
		return

	# Deal damage midway through attack animation (only once per attack)
	if not attack_hit and animation_player and animation_player.current_animation_position > 0.5:
		attack_hit = true
		_deal_attack_damage()

	# Transition when animation finished
	if animation_player and not animation_player.is_playing():
		attack_started = false
		change_state(State.CHASE)


func _jump_behavior(_delta: float) -> void:
	# Start jump attack (only once)
	if not jump_started:
		jump_started = true
		was_in_air = false
		attack_hit = false
		if animation_player:
			animation_player.play("attack2")
		# Apply jump velocity
		if target:
			var direction = (target.global_position - global_position).normalized()
			velocity.x = direction.x * walk_speed * 3
			velocity.z = direction.z * walk_speed * 3
			velocity.y = 4.0  # Jump up
		return

	# Track if we've left the ground
	if not is_on_floor():
		was_in_air = true

	# Deal damage on landing
	if was_in_air and is_on_floor():
		if not attack_hit:
			attack_hit = true
			_deal_attack_damage()
		jump_started = false
		was_in_air = false
		change_state(State.CHASE)


func _deal_attack_damage() -> void:
	# Deal damage to target if close enough (target is already limited to player/soldiers)
	if target and is_instance_valid(target) and target.has_method("take_damage"):
		var dist = global_position.distance_to(target.global_position)
		if dist < attack_range * 1.5:
			target.take_damage(1.0, self)


func _play_attack_sound() -> void:
	var audio = AudioStreamPlayer3D.new()
	var stream = load("res://assets/sounds/golem_attack2.ogg") as AudioStream
	if stream:
		audio.stream = stream
		audio.volume_db = 0.0
		audio.max_distance = 20.0
		audio.bus = "SFX"
		add_child(audio)
		audio.play()
		audio.finished.connect(func(): audio.queue_free())


func change_state(new_state: State) -> void:
	current_state = new_state


func take_damage(amount: float, attacker: Node3D = null) -> void:
	# Don't take damage from other darklings
	if attacker is Darkling:
		return

	super.take_damage(amount, attacker)

	if health > 0:
		_play_pain_sound()


func _play_pain_sound() -> void:
	var audio = AudioStreamPlayer3D.new()
	var sound_num = randi_range(1, 5)
	var stream = load("res://assets/sounds/monster_pain%d.ogg" % sound_num) as AudioStream
	if stream:
		audio.stream = stream
		audio.volume_db = 0.0
		audio.max_distance = 20.0
		audio.bus = "SFX"
		add_child(audio)
		audio.play()
		audio.finished.connect(func(): audio.queue_free())


func die() -> void:
	# Clean up meteor/audio if dying during roll
	if meteor_effect:
		meteor_effect.queue_free()
		meteor_effect = null
	if rumble_audio:
		rumble_audio.stop()
		rumble_audio.queue_free()
		rumble_audio = null

	super.die()


func is_attacking() -> bool:
	# Darkling deals damage during roll, attack, and jump states
	return current_state in [State.ROLL, State.ATTACK, State.JUMP]
