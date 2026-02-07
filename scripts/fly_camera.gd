extends Camera3D
## Fly Camera Controller
##
## Simple fly camera for exploring the world.
## Controls:
##   WASD - Move horizontally
##   Space/Shift - Move up/down
##   Mouse - Look around
##   Scroll - Adjust speed
##   Escape - Toggle mouse capture

@export var move_speed: float = 200.0
@export var look_sensitivity: float = 0.003
@export var speed_multiplier: float = 1.0

var velocity: Vector3 = Vector3.ZERO
var mouse_captured: bool = true


func _ready() -> void:
	Input.mouse_mode = Input.MOUSE_MODE_CAPTURED


func _input(event: InputEvent) -> void:
	if event is InputEventMouseMotion and mouse_captured:
		rotation.y -= event.relative.x * look_sensitivity
		rotation.x -= event.relative.y * look_sensitivity
		rotation.x = clamp(rotation.x, -PI/2, PI/2)

	if event is InputEventMouseButton:
		if event.button_index == MOUSE_BUTTON_WHEEL_UP and event.pressed:
			speed_multiplier = min(10.0, speed_multiplier * 1.2)
		elif event.button_index == MOUSE_BUTTON_WHEEL_DOWN and event.pressed:
			speed_multiplier = max(0.1, speed_multiplier / 1.2)

	if event is InputEventKey and event.pressed:
		if event.keycode == KEY_ESCAPE:
			mouse_captured = not mouse_captured
			Input.mouse_mode = Input.MOUSE_MODE_CAPTURED if mouse_captured else Input.MOUSE_MODE_VISIBLE
		elif event.keycode == KEY_T:
			# Fast forward time
			var sky = get_parent().get_node_or_null("Sky")
			if sky and "time_of_day" in sky:
				sky.time_of_day += 0.05


func _physics_process(delta: float) -> void:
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

	# Transform input direction by camera rotation (but keep Y global)
	var forward = -transform.basis.z
	var right = transform.basis.x
	forward.y = 0
	forward = forward.normalized()
	right.y = 0
	right = right.normalized()

	var move_dir = forward * -input_dir.z + right * input_dir.x + Vector3.UP * input_dir.y

	velocity = move_dir * move_speed * speed_multiplier
	position += velocity * delta
