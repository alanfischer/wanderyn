extends Creature
class_name Soldier
## Soldier NPC - friendly characters that follow the story
##
## Soldiers can talk, walk to waypoints, and fight when attacked.

signal voice_finished

enum State { IDLE, WALK, RUN, TALK, COMBAT }

@export_group("Soldier")
@export var soldier_name: String = ""  # Bob, Jeff, Fred, etc.
@export var skin_index: int = -1  # -1 = random, 0-2 = specific skin (from entity "body" property)

var current_state: State = State.IDLE
var is_hostile: bool = false
var idle_timer: float = 0.0
var current_idle_anim: int = 0
var voice_player: AudioStreamPlayer3D = null
var current_line: int = 0
var walk_target_point: Node3D = null
var has_sword: bool = false
var sword_node: Node3D = null
var sword_swing_player: AudioStreamPlayer3D = null

# Head/neck tracking for looking at player (C++ NECK = bone 8 "Bip01 Head")
var skeleton: Skeleton3D = null
var head_bone_idx: int = -1
var head_rotation: Quaternion = Quaternion.IDENTITY
var look_target: Vector3 = Vector3.ZERO

# Eye tracking (C++ LEFT_EYE=28 "Bip01 L Eye", RIGHT_EYE=27 "Bip01 R Eye")
var left_eye_bone_idx: int = -1
var right_eye_bone_idx: int = -1
var eye_parent_bone_idx: int = -1  # C++ EYE_PARENT=9 "Bip01 HeadNub"


func _ready() -> void:
	super._ready()
	walk_speed = 1.625  # 13 units/sec * 0.125 scale
	run_speed = 4.75   # 38 units/sec * 0.125 scale
	health = 1.0
	target_distance = 1.0  # Must be < ARRIVAL_DISTANCE so soldiers walk close enough to waypoints

	# Randomize skin (original: setMaterialSkin(randomInt(0, getNumMaterialSkins())))
	_apply_random_skin()

	_setup_voice_player()
	_setup_head_tracking()

	# All soldiers except Bob hold a sword (C++ Soldier.cpp:361)
	if soldier_name != "Bob":
		_hold_sword()


func _apply_random_skin() -> void:
	# Soldier has coordinated skins (body + armor matched by index)
	# Original: setMaterialSkin set from entity "body" property, or random if not specified
	# 3 body variants, 2 armor variants (armor wraps for skin 2)
	var skin_map = {
		"g_body": [
			"res://assets/models/Soldier/g_body1.bmp",
			"res://assets/models/Soldier/g_body2.bmp",
			"res://assets/models/Soldier/g_body3.bmp"
		],
		"g_armor": [
			"res://assets/models/Soldier/g_armor1.bmp",
			"res://assets/models/Soldier/g_armor2.bmp"
		]
	}
	if skin_index >= 0:
		apply_skin(skin_map, skin_index)
	else:
		randomize_skin(skin_map, 3)  # 3 total skins (armor wraps)


func _setup_voice_player() -> void:
	voice_player = AudioStreamPlayer3D.new()
	voice_player.bus = "Voice"
	voice_player.volume_db = 6.0
	# Position at head height (soldier is ~1.5 units tall after scaling)
	voice_player.position = Vector3(0, 1.2, 0)
	# 3D audio settings for clear positional sound
	voice_player.max_distance = 30.0
	voice_player.unit_size = 2.0  # Sound drops off over shorter distance
	voice_player.attenuation_model = AudioStreamPlayer3D.ATTENUATION_INVERSE_DISTANCE
	voice_player.attenuation_filter_cutoff_hz = 5000  # Muffle distant sound
	voice_player.attenuation_filter_db = -12.0
	add_child(voice_player)
	voice_player.finished.connect(_on_voice_finished)


func _setup_head_tracking() -> void:
	skeleton = _find_skeleton(self)
	if skeleton == null:
		return

	# Head/neck bone (C++ NECK = bone 8 "Bip01 Head")
	var head_names = ["Bip01 Head", "Head", "head", "Bip01_Head"]
	for bone_name in head_names:
		head_bone_idx = skeleton.find_bone(bone_name)
		if head_bone_idx != -1:
			break

	# Eye bones (C++ LEFT_EYE=28 "Bip01 L Eye", RIGHT_EYE=27 "Bip01 R Eye")
	left_eye_bone_idx = skeleton.find_bone("Bip01 L Eye")
	right_eye_bone_idx = skeleton.find_bone("Bip01 R Eye")
	# Eye parent used for inverse base transform (C++ EYE_PARENT=9 "Bip01 HeadNub")
	eye_parent_bone_idx = skeleton.find_bone("Bip01 HeadNub")



func _hold_sword() -> void:
	if skeleton == null:
		return

	var hand_bone_idx = skeleton.find_bone("Bip01 R Fing")
	if hand_bone_idx == -1:
		push_warning("Soldier: Could not find 'Bip01 R Fing' bone for sword")
		return

	# Create BoneAttachment3D targeting the hand bone
	var attachment = BoneAttachment3D.new()
	attachment.bone_name = "Bip01 R Fing"
	attachment.bone_idx = hand_bone_idx
	skeleton.add_child(attachment)

	# Load and instantiate the sword model
	var sword_scene = load("res://assets/models/Sword/sword.glb") as PackedScene
	if sword_scene == null:
		push_warning("Soldier: Could not load sword model")
		return

	sword_node = sword_scene.instantiate()
	attachment.add_child(sword_node)

	# Apply 90° Y rotation (C++ makeMatrix3x3FromY(toRad(90)))
	sword_node.rotation.y = deg_to_rad(90)

	# Audio player for swing sounds (C++ rolloff 0.1)
	sword_swing_player = AudioStreamPlayer3D.new()
	sword_swing_player.bus = "SFX"
	sword_swing_player.max_distance = 20.0
	sword_swing_player.unit_size = 2.0
	sword_swing_player.attenuation_model = AudioStreamPlayer3D.ATTENUATION_INVERSE_DISTANCE
	add_child(sword_swing_player)

	has_sword = true


func _find_skeleton(node: Node) -> Skeleton3D:
	if node is Skeleton3D:
		return node
	for child in node.get_children():
		var result = _find_skeleton(child)
		if result:
			return result
	return null


func _update_head_tracking(delta: float) -> void:
	if skeleton == null or is_dead or head_bone_idx == -1:
		return

	# Get target point (player's head position)
	if target and is_instance_valid(target):
		if target.is_in_group("player"):
			var camera = target.get_node_or_null("Camera3D")
			look_target = camera.global_position if camera else target.global_position + Vector3(0, 1.5, 0)
		else:
			look_target = target.global_position + Vector3(0, 1.0, 0)
	else:
		head_rotation = head_rotation.slerp(Quaternion.IDENTITY, delta * 3.0)
		return

	# Matching C++ Soldier::update() neck tracking (lines 305-328)
	# v1 = soldier's forward direction (horizontal)
	var soldier_fwd = global_transform.basis.z
	soldier_fwd.y = 0
	soldier_fwd = soldier_fwd.normalized()

	# v2 = horizontal direction to target
	var to_target = (look_target - global_position)
	to_target.y = 0
	to_target = to_target.normalized()

	# Geometrically correct angle (the C++ formula was an approximation that
	# only worked with its 0.8 clamp — acos gives the true angle at any range)
	var dot_val = soldier_fwd.dot(to_target)
	var angle = acos(clamp(dot_val, -1.0, 1.0))

	# Sign from cross product: positive cross.y = target to the right
	var sign_val = 1.0 if soldier_fwd.cross(to_target).y > 0 else -1.0
	angle *= sign_val

	# Clamp to ±0.628 rad (~36°) matching original C++ max range
	angle = clamp(angle, -0.628, 0.628)

	# Rotation around Z axis (matches C++ makeMatrix3x3FromZ)
	var target_rot = Quaternion.from_euler(Vector3(0, 0, angle))

	# Slerp at dt*10, clamped to [0,1] (matches C++ speed)
	var blend = clamp(delta * 10.0, 0.0, 1.0)
	head_rotation = head_rotation.slerp(target_rot, blend)


func _update_eye_tracking() -> void:
	if skeleton == null or is_dead:
		return
	if left_eye_bone_idx == -1 and right_eye_bone_idx == -1:
		return

	if not (target and is_instance_valid(target)):
		for eye_idx in [left_eye_bone_idx, right_eye_bone_idx]:
			if eye_idx != -1:
				skeleton.set_bone_global_pose_override(eye_idx, Transform3D.IDENTITY, 0.0, false)
		return

	# Compute FULL yaw from body forward to target (same method as head tracking)
	# Both head and eye overrides are absolute in skeleton space, so each needs the full angle
	var soldier_fwd = global_transform.basis.z
	soldier_fwd.y = 0
	soldier_fwd = soldier_fwd.normalized()

	var to_target_h = (look_target - global_position)
	to_target_h.y = 0
	to_target_h = to_target_h.normalized()

	var dot_val = soldier_fwd.dot(to_target_h)
	var full_yaw = acos(clamp(dot_val, -1.0, 1.0))
	var sign_val = 1.0 if soldier_fwd.cross(to_target_h).y > 0 else -1.0
	full_yaw *= sign_val

	# Eyes can rotate further than head (head ±36°, eyes up to ±85° total)
	full_yaw = clamp(full_yaw, -1.5, 1.5)

	for eye_idx in [left_eye_bone_idx, right_eye_bone_idx]:
		if eye_idx == -1:
			continue

		skeleton.set_bone_global_pose_override(eye_idx, Transform3D.IDENTITY, 0.0, false)

		# Pitch from eye position to target (full 3D)
		var bone_pose = skeleton.get_bone_global_pose(eye_idx)
		var eye_world_pos = skeleton.to_global(bone_pose.origin)
		var to_target_3d = look_target - eye_world_pos
		var dist_h = Vector2(to_target_3d.x, to_target_3d.z).length()
		var eye_pitch = atan2(to_target_3d.y, dist_h)
		eye_pitch = clamp(eye_pitch, -0.5, 0.5)

		# Build rotation: yaw around Z, pitch around X (in rest frame)
		var eye_quat = Quaternion(Vector3(0, 0, 1), full_yaw) * Quaternion(Vector3(1, 0, 0), eye_pitch)

		# Apply to REST pose (absolute in skeleton space, like head does)
		var rest_pose = skeleton.get_bone_global_rest(eye_idx)
		var final_pose = Transform3D(rest_pose.basis * Basis(eye_quat), bone_pose.origin)
		skeleton.set_bone_global_pose_override(eye_idx, final_pose, 1.0, true)


func _apply_head_rotation() -> void:
	if skeleton == null or head_bone_idx == -1:
		return

	# Clear all overrides when dead so death animation plays correctly
	if is_dead:
		skeleton.set_bone_global_pose_override(head_bone_idx, Transform3D.IDENTITY, 0.0, false)
		for eye_idx in [left_eye_bone_idx, right_eye_bone_idx]:
			if eye_idx != -1:
				skeleton.set_bone_global_pose_override(eye_idx, Transform3D.IDENTITY, 0.0, false)
		return

	if head_rotation.is_equal_approx(Quaternion.IDENTITY):
		skeleton.set_bone_global_pose_override(head_bone_idx, Transform3D.IDENTITY, 0.0, false)
		return

	# Clear override temporarily to get true animated pose
	skeleton.set_bone_global_pose_override(head_bone_idx, Transform3D.IDENTITY, 0.0, false)

	# Get animated pose (position from animation) and rest pose (base rotation)
	var animated_pose = skeleton.get_bone_global_pose(head_bone_idx)
	var rest_pose = skeleton.get_bone_global_rest(head_bone_idx)

	# Apply our rotation to rest basis, but keep animated position
	var rotated_basis = rest_pose.basis * Basis(head_rotation)
	var final_pose = Transform3D(rotated_basis, animated_pose.origin)
	skeleton.set_bone_global_pose_override(head_bone_idx, final_pose, 1.0, true)


func _think(delta: float) -> void:
	if target == null:
		target = find_player()

	match current_state:
		State.IDLE:
			_idle_behavior(delta)
		State.WALK:
			_walk_behavior(delta)
		State.RUN:
			_run_behavior(delta)
		State.TALK:
			_talk_behavior(delta)
		State.COMBAT:
			_combat_behavior(delta)


func _process(delta: float) -> void:
	_update_head_tracking(delta)
	_apply_head_rotation()
	# Eye tracking runs after head override so eye positions account for neck turn
	_update_eye_tracking()


func _idle_behavior(delta: float) -> void:
	velocity.x = 0
	velocity.z = 0

	# Sword holders use swordHoldStand exclusively (C++ "SwordIdle" action)
	if has_sword:
		play_animation("swordHoldStand")
		return

	# Play idle animation immediately if not already playing one
	if animation_player and not animation_player.current_animation.begins_with("idle"):
		play_animation("idle1")
		idle_timer = 0.0
		return

	# Cycle through idle animations
	idle_timer += delta
	if idle_timer > 5.0:
		idle_timer = 0.0
		current_idle_anim = (current_idle_anim + 1) % 3
		match current_idle_anim:
			0: play_animation("idle1")
			1: play_animation("idle2")
			2: play_animation("idle3")


func _walk_behavior(delta: float) -> void:
	# If no waypoint, go idle (don't walk toward player)
	if walk_target_point == null:
		change_state(State.IDLE)
		return

	var move_target = walk_target_point

	# Use horizontal distance (ignore Y) for arrival check
	var diff = move_target.global_position - global_position
	var dist = Vector2(diff.x, diff.z).length()

	if dist < target_distance:
		walk_target_point = null
		change_state(State.IDLE)
		return

	if dist > target_distance * 2:
		change_state(State.RUN)
		return

	# Face and move toward target (horizontal only)
	var direction = move_target.global_position - global_position
	direction.y = 0
	if direction.length() > 0.01:
		direction = direction.normalized()
	if direction.length() > 0.1:
		var target_angle = atan2(direction.x, direction.z)
		rotation.y = lerp_angle(rotation.y, target_angle, turn_speed * delta)

	velocity.x = direction.x * walk_speed
	velocity.z = direction.z * walk_speed

	play_animation("walk")


func _run_behavior(delta: float) -> void:
	# If no waypoint, go idle (don't run toward player)
	if walk_target_point == null:
		change_state(State.IDLE)
		return

	var move_target = walk_target_point

	# Use horizontal distance (ignore Y) for arrival check
	var diff = move_target.global_position - global_position
	var dist = Vector2(diff.x, diff.z).length()

	if dist < target_distance:
		walk_target_point = null
		change_state(State.IDLE)
		return

	if dist < target_distance * 2:
		change_state(State.WALK)
		return

	# Face and move toward target (horizontal only)
	var direction = move_target.global_position - global_position
	direction.y = 0
	if direction.length() > 0.01:
		direction = direction.normalized()
	if direction.length() > 0.1:
		var target_angle = atan2(direction.x, direction.z)
		rotation.y = lerp_angle(rotation.y, target_angle, turn_speed * delta)

	velocity.x = direction.x * run_speed
	velocity.z = direction.z * run_speed

	play_animation("run")


func _talk_behavior(_delta: float) -> void:
	velocity.x = 0
	velocity.z = 0

	# Stay in talk state until voice finishes (handled by signal)
	if not voice_player.playing and animation_player and not animation_player.is_playing():
		change_state(State.IDLE)


func _combat_behavior(delta: float) -> void:
	if target == null or not is_hostile:
		change_state(State.IDLE)
		return

	var dist = get_distance_to_target()
	face_target(delta)

	if dist > 2.0:
		# Move toward target
		var direction = (target.global_position - global_position).normalized()
		direction.y = 0
		velocity.x = direction.x * run_speed
		velocity.z = direction.z * run_speed
		play_animation("swordReady")
	else:
		# Attack
		velocity.x = 0
		velocity.z = 0
		# Play swing sound when attack animation starts (C++ sword_swing1-7.ogg, random)
		if animation_player and animation_player.current_animation != "swordAttack" and sword_swing_player:
			var idx = randi_range(1, 6)
			var stream = load("res://assets/sounds/sword_swing%d.ogg" % idx) as AudioStream
			if stream:
				sword_swing_player.stream = stream
				sword_swing_player.play()
		play_animation("swordAttack", false)


func change_state(new_state: State) -> void:
	current_state = new_state
	idle_timer = 0.0


func take_damage(amount: float, attacker: Node3D = null) -> void:
	# Soldiers only take damage from non-players and non-soldiers (i.e., darklings)
	if attacker and (attacker.is_in_group("player") or attacker is Soldier):
		return

	super.take_damage(amount, attacker)

	# Become hostile when attacked (only if still alive)
	if not is_dead and attacker:
		is_hostile = true
		target = attacker
		change_state(State.COMBAT)


func die() -> void:
	# Play death sound
	var stream = load("res://assets/sounds/man_die2.ogg") as AudioStream
	if stream:
		var audio = AudioStreamPlayer3D.new()
		audio.stream = stream
		audio.volume_db = 0.0
		audio.max_distance = 20.0
		audio.bus = "SFX"
		add_child(audio)
		audio.play()

	super.die()


func talk(talk_action: String = "talk") -> void:
	change_state(State.TALK)
	play_animation(talk_action, false)


func speak(line_number: int) -> void:
	current_line = line_number
	var voice_path = "res://assets/voices/%sLine%d.ogg" % [soldier_name.to_lower(), line_number]

	var stream = load(voice_path) as AudioStream
	if stream == null:
		push_warning("Could not load voice file: " + voice_path)
		voice_finished.emit()
		return

	voice_player.stream = stream
	voice_player.play()

	change_state(State.TALK)
	play_animation("talk", true)


func is_speaking() -> bool:
	return voice_player.playing


func _on_voice_finished() -> void:
	voice_finished.emit()
	if current_state == State.TALK:
		change_state(State.IDLE)


func walk_to_story_point(point: Node3D) -> void:
	walk_target_point = point
	change_state(State.WALK)


func walk_to(destination: Node3D) -> void:
	walk_target_point = destination
	change_state(State.WALK)


func run_to(destination: Node3D) -> void:
	walk_target_point = destination
	change_state(State.RUN)


func has_reached_target() -> bool:
	if walk_target_point == null:
		return true
	# Use horizontal distance (ignore Y)
	var diff = walk_target_point.global_position - global_position
	return Vector2(diff.x, diff.z).length() < target_distance
