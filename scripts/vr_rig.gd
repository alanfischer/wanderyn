class_name VRRig
extends XROrigin3D
## The player in a headset: their eyes and hands, and what the controllers do. player.gd makes it, and asks it each
## tick for what the keys and mouse give on the desktop.
##
##   left stick            walk, the way the player looks; pressed in, run (till the stick is let go)
##   right stick           turn, an eighth of a circle at a time
##   A                     jump
##   right trigger         shoot the crossbow; go on from a title or credits screen, as A does
##
## A step in the room is a step in the game. The oar and the sword are swung by swinging them (scripts/vr_swing.gd).

const TURN := PI / 4.0
const TURN_AT := 0.7  # how far the stick goes over for a turn,
const TURN_AGAIN := 0.4  # and back before another
const DEAD := 0.15
const PULLED := 0.6
const LET_GO := 0.4
const HEAD := 0.12  # metres of room round the eyes
const STRIDE := 0.01  # the body follows the head once it is this far off,
const LIFT := 0.3  # over what is no higher, for the ground is seldom flat,
const FURTHER := 0.002  # when that gets it this much further,
const LEAN := 0.6  # and where it can't, the eyes go no further past it than this
const NEAR := 0.05

var camera := XRCamera3D.new()
var left := _hand(&"left_hand", &"grip")
## The right hand as a fist round a hilt (its -Z out past the thumb), and as it points.
var fist := _hand(&"right_hand", &"grip")
var point := _hand(&"right_hand", &"aim")

var _player: CharacterBody3D
var _turned := false
var _pulled := false
var _running := false
var _to_face := 0.0
var _facing := false  # does so: the headset knows how the head is turned
var _seen := false  # where the head was is known
var _head_was := Vector3.ZERO
## How far the eyes are past the body, which is yet to follow or has met a wall.
var _lean := Vector3.ZERO
var _room := PhysicsShapeQueryParameters3D.new()
var _models: Dictionary = {}  # hand -> the headset's own model of its controller


func _init(player: CharacterBody3D) -> void:
	name = "VRRig"
	_player = player
	top_level = true  # it turns with the stick, not as the body does, which turns with the head


func _ready() -> void:
	physics_interpolation_mode = Node.PHYSICS_INTERPOLATION_MODE_OFF
	camera.near = NEAR
	camera.far = 10000.0
	add_child(camera)
	camera.make_current()
	for hand: XRController3D in [left, fist, point]:
		add_child(hand)
	left.button_pressed.connect(_on_left_pressed)
	fist.button_pressed.connect(_on_right_pressed)
	fist.button_released.connect(_on_right_released)
	var sphere := SphereShape3D.new()
	sphere.radius = HEAD
	_room.shape = sphere
	_room.collision_mask = 1
	_show_controller(left, 0)
	_show_controller(fist, 1)
	face(_player.rotation.y)


static func _hand(tracker_name: StringName, pose_name: StringName) -> XRController3D:
	var hand := XRController3D.new()
	hand.name = "%s_%s" % [tracker_name, pose_name]
	hand.tracker = tracker_name
	hand.pose = pose_name
	return hand


## The headset's own model of the controller in a hand (Godot OpenXR Vendors'), where there is one.
func _show_controller(hand: XRController3D, which: int) -> void:
	if not ClassDB.class_exists(&"OpenXRFbRenderModel"):
		return
	var model: Node3D = ClassDB.instantiate(&"OpenXRFbRenderModel")
	model.set(&"render_model_type", which)
	hand.add_child(model)
	_models[hand] = model


## A weapon in the hand is seen instead of the controller.
func show_right_controller(shown: bool) -> void:
	if _models.has(fist):
		_models[fist].visible = shown


## Turns the world so that whichever way the head is turned in the room, it looks along way, a yaw.
func face(way: float) -> void:
	# The camera has its first pose from the headset only by the next frame.
	var tracker := XRServer.get_tracker(&"head") as XRPositionalTracker
	var pose := tracker.get_pose(&"default") if tracker else null
	_to_face = way
	_facing = pose != null and pose.has_tracking_data
	if _facing:
		camera.transform = pose.get_adjusted_transform()
	rotation = Vector3(0.0, way - _yaw_of(camera.basis), 0.0)
	_seen = false
	_lean = Vector3.ZERO
	place()


## The way a head looks across the ground, though it looks up or down.
static func _yaw_of(head: Basis) -> float:
	var ahead := -head.z
	if Vector2(ahead.x, ahead.z).length() < 0.2:
		ahead = head.y if ahead.y < 0.0 else -head.y
	return atan2(-ahead.x, -ahead.z)


## The way the player looks, in the world.
func yaw() -> float:
	return _yaw_of(global_basis * camera.basis)


## Which way to walk, for a body turned as yaw() is: x right, y back.
func walk() -> Vector2:
	var stick := left.get_vector2(&"primary")
	if stick.length() < DEAD:
		_running = false
		return Vector2.ZERO
	return Vector2(stick.x, -stick.y).limit_length(1.0)


func running() -> bool:
	return _running


func jumping() -> bool:
	return fist.is_button_pressed(&"ax_button")


## Each tick, before the body moves: the stick's turn, and the head's step across the room since the last, which the
## body takes with it as far as the walls let it.
func step() -> void:
	var over := fist.get_vector2(&"primary").x
	if absf(over) < TURN_AGAIN:
		_turned = false
	elif absf(over) > TURN_AT and not _turned:
		_turned = true
		rotation.y -= signf(over) * TURN
		_lean = _lean.rotated(Vector3.UP, -signf(over) * TURN)
		place()

	var head := camera.position
	if _seen:
		var way := global_basis * (head - _head_was)
		_lean += Vector3(way.x, 0.0, way.z)
		if _lean.length() > STRIDE:
			_follow_head()
	_seen = true
	_head_was = head


## Straight across, or over what is low where that gets the body further and leaves it standing. Never up for nothing:
## leant on a wall, a body lifted and let down each tick climbs it.
func _follow_head() -> void:
	var from := _player.global_position
	_push(_lean)
	var across := _player.global_position
	var got := _flat(across - from).length()
	if got < _lean.length() - FURTHER:
		_player.global_position = from
		_push(Vector3.UP * LIFT)
		var lifted := _player.global_position.y - from.y
		_push(_lean)
		var ground := _push(Vector3.DOWN * (lifted + 0.01))
		if _flat(_player.global_position - from).length() < got + FURTHER \
				or not _player.simulation.lands_walkable(_player, ground):
			_player.global_position = across if got > FURTHER else from
	_lean = (_lean - _flat(_player.global_position - from)).limit_length(LEAN)


func _push(way: Vector3) -> KinematicCollision3D:
	return _player.move_and_collide(way, false, _player.safe_margin)


static func _flat(way: Vector3) -> Vector3:
	return Vector3(way.x, 0.0, way.z)


func _process(_delta: float) -> void:
	if not _facing:
		face(_to_face)
	place()
	_watch_trigger()


## Puts the room round the player: its floor at their feet, its head over them, or as far past them as they lean and
## nothing is there.
func place() -> void:
	var feet := _player.global_position
	var head := camera.position
	var eyes := feet + Vector3(0.0, head.y, 0.0)
	var lean := _lean
	if _seen:
		var since := global_basis * (head - _head_was)  # the head moves on between ticks
		lean += Vector3(since.x, 0.0, since.z)
	if lean.length_squared() > 1e-6 and is_inside_tree():
		_room.transform = Transform3D(Basis.IDENTITY, eyes)
		_room.motion = lean
		var free := get_world_3d().direct_space_state.cast_motion(_room)
		if not free.is_empty():
			lean *= free[0]
	global_position = eyes + lean - global_basis * head


## The trigger is the desktop's left click.
func _watch_trigger() -> void:
	var pull := fist.get_float(&"trigger")
	if pull > PULLED and not _pulled:
		_pulled = true
		_send(&"attack", true)
		if _player.is_processing_input():
			_player.use_item()
	elif pull < LET_GO and _pulled:
		_pulled = false
		_send(&"attack", false)


func _on_left_pressed(button: String) -> void:
	if button == "primary_click":
		_running = true


func _on_right_pressed(button: String) -> void:
	if button == "ax_button":
		_send(&"use", true)


func _on_right_released(button: String) -> void:
	if button == "ax_button":
		_send(&"use", false)


## As an event, for the story waits on its screens for one.
func _send(action: StringName, pressed: bool) -> void:
	var event := InputEventAction.new()
	event.action = action
	event.pressed = pressed
	Input.parse_input_event(event)


## A knock felt in the right hand.
func knock(strength: float, seconds: float) -> void:
	fist.trigger_haptic_pulse("haptic", 0.0, strength, seconds, 0.0)
