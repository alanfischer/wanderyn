class_name SoldierLook
extends Soldier
## A soldier as Godot shows him: his scene's script, on soldier.gd, which is what he does. Here are his skins,
## his animations, his voice, his sword, and his head and eyes, which follow whoever he is minding.

signal voice_finished

@export_group("Soldier")
@export var soldier_name: String = ""  # Bob, Jeff, Fred, etc.
@export var skin_index: int = -1  # -1 = random, 0-2 = specific skin (from entity "body" property)

const IDLE_SECONDS := 5.0  # each of his idle animations, in turn, this long
const ANIMS := {
	Anim.WALKING: "walk",
	Anim.RUNNING: "run",
	Anim.CHARGING: "run",  # not "swordReady", which stands still
	Anim.TALKING: "talk",
	Anim.STRIKING: "swordAttack",
}
## His walk and run are made to go across the ground this fast (tools/gait.py); each plays as much faster or slower as
## he really goes, so that his feet keep to the ground when a slope, a turn or someone in his way slows him.
const STRIDES := {"walk": WALK_SPEED, "run": RUN_SPEED}
const PACE_EASE := 8.0  # how quickly what he is seen to go follows what he goes, a second
const RUN_PACE := 1.1  # m/s: slower than this he is seen to walk, even where he means to run (and
const WALK_PACE := 0.8  # faster than this he is seen to run): he starts off, and slows for a sharp turn, at a walk

## The three outfits (tools/model_art.py makes them, and the model): Bob's green cloth, Fred's olive and red enamel,
## and Jeff's mail, which has its own relief. Then the classic model's (Classic), whose armor wraps for the third.
const SKINS := {
	"soldier1": [
		"res://assets/models/Soldier/soldier1.jpg",
		{
			"albedo_texture": "res://assets/models/Soldier/soldier2.jpg",
			"roughness_texture": "res://assets/models/Soldier/soldier2_rough.jpg",
			"metallic_texture": "res://assets/models/Soldier/soldier2_rough.jpg",
		},
		{
			"albedo_texture": "res://assets/models/Soldier/soldier3.jpg",
			"normal_texture": "res://assets/models/Soldier/soldier3_normal.jpg",
			"roughness_texture": "res://assets/models/Soldier/soldier3_rough.jpg",
			"metallic_texture": "res://assets/models/Soldier/soldier3_rough.jpg",
		},
	],
	"g_body": [
		"res://assets/models/classic/Soldier/g_body1.bmp",
		"res://assets/models/classic/Soldier/g_body2.bmp",
		"res://assets/models/classic/Soldier/g_body3.bmp",
	],
	"g_armor": [
		"res://assets/models/classic/Soldier/g_armor1.bmp",
		"res://assets/models/classic/Soldier/g_armor2.bmp",
	],
}

## Each leg's hip, knee and ankle.
const LEGS := [["Bip01 L Leg", "Bip01 L Leg1", "Bip01 L Foot"], ["Bip01 R Leg", "Bip01 R Leg1", "Bip01 R Foot"]]

## What his body is made of, dead (Ragdoll).
static var PARTS := Ragdoll.person(["Bip01 Pelvis", "Bip01 Spine1", "Bip01 Head"],
	[["Bip01 L Arm1", "Bip01 L Arm2", "Bip01 L Hand"], ["Bip01 R Arm1", "Bip01 R Arm2", "Bip01 R Hand"]], LEGS)

var going := Vector3.ZERO  # how he was moving as the blow that killed him landed, and what that adds
var knocked := Vector3.ZERO
var idle_time: float = 0.0
var pace := 0.0  # how fast he goes across the ground, eased
var striding := false  # seen to run, not walk
var voice_player: AudioStreamPlayer3D = null
var mouth: Mouth = null
var blink: Blink = null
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


## wanderyn_monster_soldier: its targetname is who it is, its body which skin (C++ default 0:
## Bob 0, Fred 1, Jeff 2).
func setup(ent: Dictionary) -> void:
	soldier_name = ent.get("targetname", "")
	skin_index = int(ent.get("body", "0"))


func _ready() -> void:
	super()
	_setup_voice_player()
	_setup_head_tracking()
	put_on_skin()
	if skeleton:
		mouth = Mouth.new()
		mouth.soldier = self
		skeleton.add_child(mouth)
		FootIK.stand(self, skeleton, LEGS)

	# All soldiers except Bob hold a sword (C++ Soldier.cpp:361)
	if soldier_name != "Bob":
		_hold_sword()


## His outfit, and what goes by the model that wears it: at first, and again if that changes (Classic).
func put_on_skin() -> void:
	CreatureLook.skin(self, SKINS, skin_index if skin_index >= 0 else randi() % 3)
	if blink:
		blink.free()
	blink = Blink.on(self)
	if skeleton:
		Ragdoll.measure(skeleton, PARTS)


func _setup_voice_player() -> void:
	voice_player = AudioStreamPlayer3D.new()
	voice_player.bus = "Voice"
	voice_player.volume_db = 6.0
	# At his mouth (soldier.tscn scales him to about 1.8 m tall)
	voice_player.position = Vector3(0, 1.6, 0)
	# 3D audio settings for clear positional sound
	voice_player.max_distance = 30.0
	voice_player.unit_size = 2.0  # Sound drops off over shorter distance
	voice_player.attenuation_model = AudioStreamPlayer3D.ATTENUATION_INVERSE_DISTANCE
	voice_player.attenuation_filter_cutoff_hz = 5000  # Muffle distant sound
	voice_player.attenuation_filter_db = -12.0
	add_child(voice_player)
	voice_player.finished.connect(voice_finished.emit)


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
	if skeleton == null or head_bone_idx == -1:
		return

	# Get target point (player's head position)
	if target and is_instance_valid(target):
		if target.is_in_group("player"):
			look_target = target.camera.global_position  # in a headset, the player's own head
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
	if skeleton == null:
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


func _process(delta: float) -> void:
	_update_head_tracking(delta)
	_apply_head_rotation()
	# Eye tracking runs after head override so eye positions account for neck turn
	_update_eye_tracking()


func _anim_name(anim: int) -> String:
	if anim == Anim.STANDING:
		# Sword holders use swordHoldStand exclusively (C++ "SwordIdle" action)
		return "swordHoldStand" if has_sword else "idle%d" % (1 + int(idle_time / IDLE_SECONDS) % 3)
	return ANIMS.get(anim, "")


func animate(anim: int) -> void:
	idle_time = idle_time + get_physics_process_delta_time() if anim == Anim.STANDING else 0.0
	if anim == Anim.RUNNING or anim == Anim.CHARGING:
		striding = pace > (WALK_PACE if striding else RUN_PACE)
		if not striding:
			anim = Anim.WALKING
	super(anim)


func tick(dt: float) -> void:
	var was := global_position
	super(dt)
	if dt > 0.0:
		pace = lerpf(pace, flat(global_position - was).length() / dt, 1.0 - exp(-PACE_EASE * dt))
	if animation_player:
		var stride: float = STRIDES.get(String(animation_player.current_animation), 0.0)
		animation_player.speed_scale = clampf(pace / stride, 0.5, 1.6) if stride > 0.0 else 1.0


## His head and eyes follow his target every frame (_process), so there is nothing to do here.
func attend(_dt: float) -> void:
	pass


func swing() -> void:
	if sword_swing_player:
		sword_swing_player.stream = load("res://assets/sounds/sword_swing%d.ogg" % randi_range(1, 6))
		sword_swing_player.play()


func pained() -> void:
	pass


func take_damage(amount: float, attacker: Node3D) -> bool:
	going = velocity
	knocked = Ragdoll.blow_from(self, attacker)
	return super(amount, attacker)


## He falls as a body does, from the pose he is in: there is no animation of it here.
func animate_once(anim: int) -> void:
	if anim == Anim.FALLING:
		animation_player.pause()
	else:
		super(anim)


func died() -> void:
	CreatureLook.sound(self, load("res://assets/sounds/man_die2.ogg"))
	set_process(false)  # he minds nobody now
	if blink:
		blink.stop()
	if voice_player.playing:  # his line is cut off, or the story would wait for the end of it
		voice_player.stop()
		voice_finished.emit()
	if skeleton:
		Ragdoll.fall(self, skeleton, PARTS, world_mask, going, knocked)
	if sword_node:
		Ragdoll.drop(self, sword_node, world_mask, going + knocked * 0.5)


## Says his line number, talking while it plays; voice_finished once it has.
func speak(line_number: int) -> void:
	var line := "%sLine%d" % [soldier_name.to_lower(), line_number]
	var voice_path := "res://assets/voices/%s.ogg" % line

	var stream = load(voice_path) as AudioStream
	if stream == null:
		push_warning("Could not load voice file: " + voice_path)
		voice_finished.emit()
		return

	voice_player.stream = stream
	voice_player.play()
	if mouth:
		mouth.say(line)
	talk()


func is_speaking() -> bool:
	return voice_player.playing
