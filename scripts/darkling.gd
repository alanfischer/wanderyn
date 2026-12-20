extends Creature
class_name Darkling
## Darkling monster - hostile creatures that attack the player
##
## Darklings spawn from meteors (if spawn_as_meteor=true), crash into the ground
## rolling, then stand up and attack the player. What a darkling decides is its brain,
## scripts/darkling/darkling_brain.gd, which the calculator runs too (as the C++
## native/tools/gdsub.py makes of it); this is its body: what the brain sees and does.

const Brain := preload("res://scripts/darkling/darkling_brain.gd")
## The brain's states.
const State := Brain.State

@export_group("Darkling")
@export var spawn_as_meteor: bool = true  # If true, spawn from sky as meteor
@export var initial_target_name: String = ""  # Name of initial target (Bob, Jeff, Fred, or Player)
@export var skin_index: int = -1  # -1 = random, 0-2 = specific skin (from entity "body" property)

const METEOR_SCENE: PackedScene = preload("res://assets/models/Meteor/meteor.glb")
const RUMBLE_SOUND: AudioStream = preload("res://assets/sounds/rocketrumble1.ogg")
const IMPACT_SOUND: AudioStream = preload("res://assets/sounds/mortarhit.ogg")
const ROLL_SPEED: float = 20.0  # Meteor roll speed (units/sec)
const SPAWN_OFFSET: Vector3 = Vector3(5.0, 10.0, 0.0)  # Offset when spawning (horizontal, up)

var brain := Brain.new()
var current_state: State:
	get:
		return brain.state
var meteor_effect: MeshInstance3D = null
var rumble_audio: AudioStreamPlayer3D = null
var spawn_position: Vector3 = Vector3.ZERO  # Original spawn position


## wanderyn_monster_darkling: body is its skin, and only body 1 falls from the sky
## (Darkling.cpp:219-222); target is who it goes for first.
func setup(ent: Dictionary) -> void:
	skin_index = int(ent.get("body", "-1"))
	spawn_as_meteor = skin_index == 1
	initial_target_name = ent.get("target", "Player")


func _ready() -> void:
	super._ready()
	walk_speed = 1.75  # 14 units/sec * 0.125 scale
	health = 2.0
	target_distance = 1.5

	# Randomize skin (original: setMaterialSkin(randomInt(0, getNumMaterialSkins())))
	_apply_random_skin()

	# Store original spawn position
	spawn_position = global_position

	brain.body = self
	brain.start(spawn_as_meteor)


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
	brain.think(delta)


# What the brain sees (darkling_brain_host.gd hands each on to here).

func has_target() -> bool:
	return target != null and is_instance_valid(target)


func distance_to_target() -> float:
	return get_distance_to_target()


func target_distance_from_spawn() -> float:
	var diff = target.global_position - spawn_position
	return Vector2(diff.x, diff.z).length()


func sees_target() -> bool:
	return _can_see_target()


func on_ground() -> bool:
	return on_floor


func rolled_into_something() -> bool:
	if not (on_floor or is_on_wall() or get_slide_collision_count() > 0):
		return false
	# Deal damage to player or soldiers we collided with during roll
	for i in get_slide_collision_count():
		var collision = get_slide_collision(i)
		var collider = collision.get_collider()
		if collider and (collider.is_in_group("player") or collider is Soldier):
			if collider.has_method("take_damage"):
				collider.take_damage(1.0, self)
	return true


func height_above_spawn() -> float:
	return global_position.y - spawn_position.y


func animation_over() -> bool:
	return animation_player != null and not animation_player.is_playing()


func animation_time() -> float:
	return animation_player.current_animation_position if animation_player else 0.0


# What the brain does.

## Clear target if it's dead (matches original behavior)
func drop_dead_target() -> void:
	if target and is_instance_valid(target):
		if target.has_method("is_dead") and target.is_dead:
			target = null
		elif target is Creature and target.is_dead:
			target = null


## If no valid target after landing, fall back to Player (matches original)
func target_player() -> void:
	target = find_player()


func choose_target() -> void:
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


## Darkling is hidden, waiting for target to approach
func hide_away() -> void:
	velocity = Vector3.ZERO

	# Hide the mesh while waiting
	if mesh_instance and mesh_instance.visible:
		mesh_instance.visible = false

	# Disable collision while waiting
	collision_layer = 0
	collision_mask = 0


func fall_from_sky() -> void:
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


func roll_toward_target() -> void:
	# Calculate direction to target
	var dir = (target.global_position - global_position).normalized()
	# Ensure we're moving downward
	if dir.y > -0.3:
		dir.y = -0.3
		dir = dir.normalized()

	# Use reasonable velocity (not too fast to avoid tunneling)
	velocity = dir * ROLL_SPEED

	play_animation("roll")


func land() -> void:
	_on_roll_impact()


func stand_up() -> void:
	# Play roll to stand animation (only start it once)
	if animation_player and animation_player.current_animation != "rollToStand":
		animation_player.play("rollToStand")


func stop() -> void:
	velocity.x = 0
	velocity.z = 0


func walk_toward_target() -> void:
	# Walk toward target (horizontal only)
	var direction = target.global_position - global_position
	direction.y = 0
	if direction.length() > 0.01:
		direction = direction.normalized()
	velocity.x = direction.x * walk_speed
	velocity.z = direction.z * walk_speed


func animate(anim: int) -> void:
	play_animation("walk" if anim == Brain.Anim.WALKING else "idle")


func strike() -> void:
	if animation_player:
		animation_player.play("attack1")
	_play_attack_sound()


func leap() -> void:
	if animation_player:
		animation_player.play("attack2")
	# Apply jump velocity
	if target:
		var direction = (target.global_position - global_position).normalized()
		velocity.x = direction.x * walk_speed * 3
		velocity.z = direction.z * walk_speed * 3
		velocity.y = 4.0  # Jump up


func hurt_target(reach: float) -> void:
	# Deal damage to target if close enough (target is already limited to player/soldiers)
	if target and is_instance_valid(target) and target.has_method("take_damage"):
		var dist = global_position.distance_to(target.global_position)
		if dist < reach:
			target.take_damage(1.0, self)


func _find_target_by_name(target_name: String) -> Node3D:
	if target_name == "Player":
		return find_player()

	# Try to find soldier through StoryManager (by its path, so that a scene loaded without the
	# game's autoloads, as native/tools/render_sprites.gd does, still loads this)
	var story_manager := get_node_or_null(^"/root/StoryManager")
	if story_manager and story_manager.soldiers.has(target_name):
		var soldier = story_manager.soldiers[target_name]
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
	var story_manager := get_node_or_null(^"/root/StoryManager")
	if story_manager:
		for soldier_name in story_manager.soldiers:
			var soldier = story_manager.soldiers[soldier_name]
			if soldier and is_instance_valid(soldier) and not soldier.is_dead:
				var diff = soldier.global_position - global_position
				var dist = Vector2(diff.x, diff.z).length()
				if dist < closest_dist:
					closest = soldier
					closest_dist = dist

	return closest


func _create_meteor_effect() -> void:
	# Load meteor model
	meteor_effect = METEOR_SCENE.instantiate() as MeshInstance3D
	if meteor_effect:
		meteor_effect.scale = Vector3(0.025, 0.025, 0.025)
		# Make it semi-transparent
		meteor_effect.transparency = 0.4
		add_child(meteor_effect)


func _start_rumble_sound() -> void:
	rumble_audio = AudioStreamPlayer3D.new()
	# Restarted as it ends, so streamed: as a web sample it is copied whole each time (see AudioManager).
	rumble_audio.playback_type = AudioServer.PLAYBACK_TYPE_STREAM
	rumble_audio.stream = RUMBLE_SOUND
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


func _on_roll_impact() -> void:
	# Play impact sound
	var impact_audio = AudioStreamPlayer3D.new()
	impact_audio.stream = IMPACT_SOUND
	impact_audio.volume_db = 6.0
	impact_audio.max_distance = 30.0
	impact_audio.bus = "SFX"
	add_child(impact_audio)
	impact_audio.play()
	impact_audio.finished.connect(impact_audio.queue_free)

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
	return brain.attacking()
