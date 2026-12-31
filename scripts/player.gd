extends PmoveCharacter3D
## First-Person Player Controller
##
## Movement is pmove's GoldSrc walk (stepping, sliding, friction, air control);
## this script feeds it input and handles look, items and underwater fog.
##
## Controls:
##   WASD - Move
##   Space - Jump
##   Shift - Sprint
##   Mouse - Look around
##   Left Click - Use item (attack)
##   Escape - Toggle mouse capture
##
## In a headset scripts/vr_rig.gd stands in for all of these: the camera is the player's own head, and what they hold is
## in their right hand (scripts/vr_swing.gd).
##
## On a touch screen the TouchControls autoload presses the same actions and calls look().

@export_group("Camera")
@export var mouse_sensitivity: float = 0.003

@export_group("Boundaries")
@export var use_bounds: bool = true
@export var bounds_min: Vector2 = Vector2(-100, -100)  ## Min X, Z
@export var bounds_max: Vector2 = Vector2(100, 100)    ## Max X, Z

@onready var camera: Camera3D = $Camera3D

var mouse_captured: bool = true
var is_underwater: bool = false
var cached_environment: Environment = null
var water_node: Node3D = null
var held_item: WeaponLook = null
var rig: VRRig = null  # in a headset

const STEP_HEIGHT: float = 0.45  # GoldSrc sv_stepsize, 18 map units at 0.025 m; the cathedral's stairs rise 16

const UNDERWATER_FOG := {
	&"fog_light_color": Color(0.1, 0.2, 0.3),  # Dark blue-green
	&"fog_density": 0.15,
	&"fog_sky_affect": 1.0,
}

## The level's own fog, put back on coming up.
var _air_fog := {}


func _ready() -> void:
	config = _make_movement_config()
	Creature.gravity = config.gravity  # everyone falls as the player does
	super()
	# As in Wizard Wars. Godot's own millimetre leaves the body, pressed on a wall, so near it that the map's hulls
	# refuse it every way it could go, back too.
	safe_margin = 0.01
	floor_block_on_wall = false
	add_to_group("player")
	if VR.active:
		_put_on_headset()
	else:
		Input.mouse_mode = Input.MOUSE_MODE_CAPTURED
	_restore_weapon()


func _put_on_headset() -> void:
	camera.queue_free()
	rig = VRRig.new(self)
	add_child(rig)
	camera = rig.camera


## Turned to look along yaw.
func face(yaw: float) -> void:
	rotation.y = yaw
	if rig:
		rig.face(yaw)


## Who the player is to the creatures (creature.gd's kind()).
func kind() -> int:
	return Creature.Kind.PLAYER


func _make_movement_config() -> MovementConfig:
	var cfg := MovementConfig.new()
	# pmove's "walk" modifier slows to walk_mult of max_speed, so sprint is the
	# cap and not sprinting is walking.
	cfg.max_speed = PlayerSpeeds.SPRINT
	cfg.walk_mult = PlayerSpeeds.WALK / PlayerSpeeds.SPRINT
	cfg.jump_speed = PlayerSpeeds.JUMP
	cfg.gravity = PlayerSpeeds.GRAVITY
	cfg.step_height = STEP_HEIGHT
	# The size is pmove's default, as in Wizard Wars: GoldSrc's player hull, 32 x 32 x 72 map
	# units (the capsule in player.tscn), with the eye 64 above the floor (its camera).
	return cfg


func _restore_weapon() -> void:
	# Check if StoryManager has a preserved weapon from level transition
	if not StoryManager:
		return
	if StoryManager.player_weapon == null:
		return

	var weapon = StoryManager.player_weapon
	StoryManager.player_weapon = null

	# Reparent to scene and equip (silent to avoid pickup sound on level transition)
	StoryManager.remove_child(weapon)
	get_tree().root.add_child(weapon)
	pickup_item(weapon, true)


func _input(event: InputEvent) -> void:
	# A touch screen also sends its touches as a mouse; TouchControls handles the touches.
	if event is InputEventMouse and event.device == InputEvent.DEVICE_ID_EMULATION:
		return

	if event is InputEventMouseMotion and mouse_captured and Input.mouse_mode == Input.MOUSE_MODE_CAPTURED:
		look(event.relative * mouse_sensitivity)

	if event is InputEventKey and event.pressed:
		match event.keycode:
			KEY_ESCAPE:
				mouse_captured = not mouse_captured
				Input.mouse_mode = Input.MOUSE_MODE_CAPTURED if mouse_captured else Input.MOUSE_MODE_VISIBLE

	# Left click to use item (attack). A browser lets go of the mouse on its own (Escape, or
	# leaving the tab) and takes it again only on a click, so a click while it is let go takes it.
	if event is InputEventMouseButton and event.pressed and event.button_index == MOUSE_BUTTON_LEFT:
		if mouse_captured and Input.mouse_mode != Input.MOUSE_MODE_CAPTURED:
			Input.mouse_mode = Input.MOUSE_MODE_CAPTURED
		elif mouse_captured:
			use_item()


## Turns the view: x turns the body, y tilts the camera, in radians.
func look(turn: Vector2) -> void:
	rotate_y(-turn.x)
	if camera:
		camera.rotate_x(-turn.y)
		camera.rotation.x = clamp(camera.rotation.x, -PI/2 + 0.1, PI/2 - 0.1)
		pitch = camera.rotation.x


func _physics_process(delta: float) -> void:
	if rig:
		rig.step()
		rotation.y = rig.yaw()  # the body turns with the head
	super(delta)

	if camera and not rig:
		camera.position.y = eye_height

	# Check underwater state
	_update_underwater_state()

	# Clamp to boundaries if enabled
	if use_bounds:
		position.x = clamp(position.x, bounds_min.x, bounds_max.x)
		position.z = clamp(position.z, bounds_min.y, bounds_max.y)


## pmove's walk key slows down; here holding sprint is what speeds up.
func _read_input() -> void:
	if rig:
		move_input = rig.walk()
		jump = rig.jumping()
		walk = not rig.running()
		return
	super()
	walk = not Input.is_action_pressed(&"sprint")


func pickup_item(item: WeaponLook, silent: bool = false) -> void:
	# Drop current item if holding one
	if held_item:
		drop_item()

	held_item = item

	# Reparent to camera so it moves with view
	item.get_parent().remove_child(item)
	if rig:
		VRSwing.hold(item, self, rig)
		rig.show_right_controller(false)
	else:
		camera.add_child(item)

		# Position in front of camera (lower right, like holding a weapon)
		item.position = Weapon.HELD_AT
		item.rotation = Vector3(0, deg_to_rad(180), 0)

		item.take(self)
	if not silent:
		item.sound_taken()


func use_item() -> void:
	if held_item and rig:
		if held_item.shoots:  # the others hurt by being swung
			held_item.use(held_item.global_position, -rig.point.global_basis.z)
	elif held_item:
		held_item.use(held_item.global_position, -camera.global_transform.basis.z)


func drop_item() -> void:
	if held_item == null:
		return

	var item = held_item
	held_item = null
	if rig:
		rig.show_right_controller(true)

	# Reparent to level, keeping its world pose. The transform is set before
	# add_child so the physics server gets it on entering the tree; setting it
	# afterwards is a queued notification a physics tick can overwrite.
	var world_xform = item.global_transform.orthonormalized()
	var level = get_parent()
	item.get_parent().remove_child(item)
	item.transform = level.global_transform.affine_inverse() * world_xform
	level.add_child(item)

	item.let_go(-global_transform.basis.z)


func _update_underwater_state() -> void:
	if camera == null:
		return

	# Find water node if we haven't yet
	if water_node == null:
		water_node = get_tree().get_first_node_in_group("water")
		if water_node == null:
			# Try finding by script
			for node in get_tree().root.get_children():
				var found = node.find_child("Water", true, false)
				if found:
					water_node = found
					break

	if water_node == null:
		return  # No water in this level

	var was_underwater = is_underwater
	var water_y = water_node.global_position.y
	is_underwater = camera.global_position.y < water_y

	if is_underwater != was_underwater:
		_apply_underwater_fog(is_underwater)


func _apply_underwater_fog(underwater: bool) -> void:
	# Find the environment
	if cached_environment == null:
		var world_env = get_tree().get_first_node_in_group("sky")
		if world_env and world_env.get("environment"):
			cached_environment = world_env.environment
		else:
			# Try finding WorldEnvironment directly
			for node in get_tree().root.get_children():
				var we = node.find_child("*Environment*", true, false)
				if we is WorldEnvironment:
					cached_environment = we.environment
					break

	if cached_environment == null:
		return

	# Only the fog's numbers change, never fog_enabled: the Compatibility renderer (the browser's)
	# compiles whether there is fog into every shader, so turning it on or off compiles all that is
	# in view again, there and then, and the game stops for as long as that takes.
	if underwater:
		# Dense murky underwater fog
		for property in UNDERWATER_FOG:
			_air_fog[property] = cached_environment.get(property)
			cached_environment.set(property, UNDERWATER_FOG[property])
	else:
		for property in _air_fog:
			cached_environment.set(property, _air_fog[property])
