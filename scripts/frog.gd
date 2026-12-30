extends Creature
class_name Frog
## Frog - ambient creature that hops around randomly

enum State { IDLE, HOP }

var current_state: State = State.IDLE
var idle_timer: float = 0.0


func _init() -> void:
	# Frogs are small and not solid
	hull_radius = 0.1
	hull_height = 0.2
	body_mask = 1  # Only collide with world
	body_layer = 0  # Don't block anything


func _ready() -> void:
	super()
	# Two skins (original: setMaterialSkin(randomInt(0, getNumMaterialSkins())))
	CreatureLook.skin(self, {
		"frogskin": [
			"res://assets/models/Frog/frogskin1.bmp",
			"res://assets/models/Frog/frogskin2.bmp"
		]
	}, randi() % 2)


func kind() -> int:
	return Kind.FROG


func pained() -> void:
	pass


func died() -> void:
	pass


func think(delta: float) -> void:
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
	if on_floor and velocity.y <= 0:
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
