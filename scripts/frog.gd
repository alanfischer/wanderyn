extends Creature
class_name Frog
## Frog - ambient creature that hops around randomly

enum State { IDLE, HOP }

var current_state: State = State.IDLE
var idle_timer: float = 0.0


func _ready() -> void:
	super._ready()
	# Frogs are small and not solid
	collision_mask = 1  # Only collide with world
	collision_layer = 0  # Don't block anything

	# Randomize skin (original: setMaterialSkin(randomInt(0, getNumMaterialSkins())))
	_apply_random_skin()


func _apply_random_skin() -> void:
	# Frog has 2 coordinated skins
	# Original: setMaterialSkin(randomInt(0, getNumMaterialSkins()))
	var skin_map = {
		"frogskin": [
			"res://assets/models/Frog/frogskin1.bmp",
			"res://assets/models/Frog/frogskin2.bmp"
		]
	}
	randomize_skin(skin_map, 2)  # 2 total skins


func _setup_collision() -> void:
	# Smaller collision for frog
	if not has_node("CollisionShape3D"):
		var collision = CollisionShape3D.new()
		var capsule = CapsuleShape3D.new()
		capsule.radius = 0.1
		capsule.height = 0.2
		collision.shape = capsule
		collision.position.y = 0.1
		add_child(collision)


func _think(delta: float) -> void:
	match current_state:
		State.IDLE:
			_idle_behavior(delta)
		State.HOP:
			_hop_behavior(delta)


func _idle_behavior(delta: float) -> void:
	velocity.x = 0
	velocity.z = 0

	play_animation("frogIdle")

	idle_timer += delta

	# Randomly hop
	if randf() < 0.01:  # ~1% chance per frame
		_start_hop()


func _hop_behavior(_delta: float) -> void:
	play_animation("frogHop", false)

	# Check if landed
	if is_on_floor() and velocity.y <= 0:
		current_state = State.IDLE
		idle_timer = 0.0


func _start_hop() -> void:
	current_state = State.HOP

	# Random direction
	var angle = randf() * TAU
	rotation.y = angle

	# Hop forward and up
	var forward = Vector3(sin(angle), 0, cos(angle))
	velocity = forward * 2.0 + Vector3.UP * 3.0

	play_animation("frogHop", false)
