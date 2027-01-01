extends Creature
class_name Frog
## Frog - ambient creature that hops around randomly

enum State { IDLE, HOP }

## Each leg's joints down to what it stands on, front left first (FootIK.lie).
const LEGS := [["Bone15", "Bone16", "Bone17"], ["Bone19", "Bone20", "Bone21"],
	["Bone06", "Bone07", "Bone08"], ["Bone11", "Bone12", "Bone13"]]

var current_state: State = State.IDLE


func _init() -> void:
	# Frogs are small and not solid
	hull_radius = 0.1
	hull_height = 0.2
	body_mask = 1  # Only collide with world
	body_layer = 0  # Don't block anything


func _ready() -> void:
	super()
	# Two skins, tools/model_art.py's (original: setMaterialSkin(randomInt(0, getNumMaterialSkins())))
	CreatureLook.skin(self, {
		"frogskin": [
			"res://assets/models/Frog/frogskin1.jpg",
			"res://assets/models/Frog/frogskin2.jpg"
		]
	}, randi() % 2)
	FootIK.lie(self, find_children("*", "Skeleton3D", true, false)[0], LEGS)


func kind() -> int:
	return Kind.FROG


func pained() -> void:
	pass


func died() -> void:
	pass


func think(_delta: float) -> void:
	match current_state:
		State.IDLE:
			_idle_behavior()
		State.HOP:
			_hop_behavior()


func _idle_behavior() -> void:
	velocity.x = 0
	velocity.z = 0

	play_animation("frogIdle")

	# Randomly hop
	if randf() < 0.01:  # ~1% chance per frame
		_start_hop()


func _hop_behavior() -> void:
	play_animation("frogHop", false)

	# Check if landed
	if on_floor and velocity.y <= 0:
		current_state = State.IDLE


func _start_hop() -> void:
	current_state = State.HOP

	# Random direction
	var angle = randf() * TAU
	rotation.y = angle

	# Hop forward and up
	var forward = Vector3(sin(angle), 0, cos(angle))
	velocity = forward * 2.0 + Vector3.UP * 3.0

	play_animation("frogHop", false)
