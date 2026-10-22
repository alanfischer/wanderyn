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
##   F - Toggle fly mode (disabled)

@export_group("Movement")
@export var walk_speed: float = 5.0
@export var sprint_speed: float = 10.0
@export var jump_velocity: float = 6.0

@export_group("Physics")
@export var gravity_multiplier: float = 1.5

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
var fly_mode: bool = false
var held_item: Item = null

const STEP_HEIGHT: float = 0.15  # Original: setStairStep(6), 6 * 0.025 = 0.15
const STAND_HEIGHT: float = 2.5  # Matches the capsule in player.tscn
const EYE_HEIGHT: float = 2.2    # Matches the camera in player.tscn

var gravity: float = ProjectSettings.get_setting("physics/3d/default_gravity")


func _ready() -> void:
	config = _make_movement_config()
	super()
	add_to_group("player")
	Input.mouse_mode = Input.MOUSE_MODE_CAPTURED
	_restore_weapon()


func _make_movement_config() -> MovementConfig:
	var cfg := MovementConfig.new()
	# pmove's "walk" modifier slows to walk_mult of max_speed, so sprint is the
	# cap and not sprinting is walking.
	cfg.max_speed = sprint_speed
	cfg.walk_mult = walk_speed / sprint_speed
	cfg.jump_speed = jump_velocity
	cfg.gravity = gravity * gravity_multiplier
	cfg.step_height = STEP_HEIGHT
	cfg.stand_height = STAND_HEIGHT
	cfg.stand_eye = EYE_HEIGHT
	cfg.crouch_height = STAND_HEIGHT * 0.5
	cfg.crouch_eye = EYE_HEIGHT * 0.5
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
	if event is InputEventMouseMotion and mouse_captured:
		rotate_y(-event.relative.x * mouse_sensitivity)
		if camera:
			camera.rotate_x(-event.relative.y * mouse_sensitivity)
			camera.rotation.x = clamp(camera.rotation.x, -PI/2 + 0.1, PI/2 - 0.1)
			pitch = camera.rotation.x

	if event is InputEventKey and event.pressed:
		match event.keycode:
			KEY_ESCAPE:
				mouse_captured = not mouse_captured
				Input.mouse_mode = Input.MOUSE_MODE_CAPTURED if mouse_captured else Input.MOUSE_MODE_VISIBLE
			#KEY_F:
			#	fly_mode = not fly_mode

	# Left click to use item (attack)
	if event is InputEventMouseButton and event.pressed and event.button_index == MOUSE_BUTTON_LEFT:
		if mouse_captured:
			use_item()


func _physics_process(delta: float) -> void:
	if fly_mode:
		_fly_movement(delta)
		move_and_slide()
	else:
		super(delta)

	if camera:
		camera.position.y = eye_height

	# Check underwater state
	_update_underwater_state()

	# Clamp to boundaries if enabled
	if use_bounds:
		position.x = clamp(position.x, bounds_min.x, bounds_max.x)
		position.z = clamp(position.z, bounds_min.y, bounds_max.y)


## pmove's walk key slows down; here holding sprint is what speeds up.
func _read_input() -> void:
	super()
	walk = not Input.is_action_pressed(&"sprint")


func _fly_movement(_delta: float) -> void:
	var input_dir := Vector3.ZERO

	if Input.is_key_pressed(KEY_W):
		input_dir.z -= 1
	if Input.is_key_pressed(KEY_S):
		input_dir.z += 1
	if Input.is_key_pressed(KEY_A):
		input_dir.x -= 1
	if Input.is_key_pressed(KEY_D):
		input_dir.x += 1
	if Input.is_key_pressed(KEY_SPACE):
		input_dir.y += 1
	if Input.is_key_pressed(KEY_SHIFT):
		input_dir.y -= 1

	input_dir = input_dir.normalized()

	var cam_basis = camera.global_transform.basis if camera else transform.basis
	var direction = cam_basis * input_dir

	velocity = direction * sprint_speed * 3.0


func pickup_item(item: Item, silent: bool = false) -> void:
	# Drop current item if holding one
	if held_item:
		drop_item()

	held_item = item

	# Reparent to camera so it moves with view
	item.get_parent().remove_child(item)
	camera.add_child(item)

	# Position in front of camera (lower right, like holding a weapon)
	item.position = Vector3(0.3, -0.3, -0.5)
	item.rotation = Vector3(0, deg_to_rad(180), 0)

	item.equipped(self, silent)


func use_item() -> void:
	if held_item:
		held_item.use()


func drop_item() -> void:
	if held_item == null:
		return

	var item = held_item
	held_item = null

	# Reparent to level, keeping its world pose. The transform is set before
	# add_child so the physics server gets it on entering the tree; setting it
	# afterwards is a queued notification a physics tick can overwrite.
	var world_xform = item.global_transform.orthonormalized()
	var level = get_parent()
	item.get_parent().remove_child(item)
	item.transform = level.global_transform.affine_inverse() * world_xform
	level.add_child(item)

	item.dropped()

	# Give it some velocity (throw forward)
	if item is RigidBody3D:
		item.linear_velocity = -global_transform.basis.z * 5.0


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

	if underwater:
		# Dense murky underwater fog
		cached_environment.fog_enabled = true
		cached_environment.fog_light_color = Color(0.1, 0.2, 0.3)  # Dark blue-green
		cached_environment.fog_density = 0.15
		cached_environment.fog_sky_affect = 1.0
		cached_environment.fog_depth_begin = 0.0
		cached_environment.fog_depth_end = 15.0  # Very short visibility
	else:
		# Restore normal fog (let sky controller handle it)
		var sky = get_tree().get_first_node_in_group("sky")
		if sky and sky.has_method("_update_fog"):
			sky._update_fog()
		else:
			cached_environment.fog_enabled = false
