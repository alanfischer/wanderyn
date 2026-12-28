extends RigidBody3D
class_name Item
## Base class for pickupable items

signal picked_up(by: Node3D)

## When it can be picked up: scripts/brains/pickup_brain.gd, which the calculator runs too (as the
## C++ extern/lite-godot/tools/gdsub.py makes of it). is_equipped is the brain's.
var pickup := preload("res://scripts/brains/pickup_brain.gd").new()

var owner_entity: Node3D = null
var is_equipped: bool:
	get:
		return not pickup.available
var mesh_instance: Node3D = null
var pickup_area: Area3D = null
var _toucher: Node3D = null  # whoever's touch the pickup brain is weighing

@export var pickup_sound: String = "res://assets/sounds/gunpickup2.ogg"
@export var pickup_radius: float = 1.0


func _ready() -> void:
	pickup.body = self
	# Find mesh child
	for child in get_children():
		if child is Node3D and not child is CollisionShape3D and not child is Area3D:
			mesh_instance = child
			break

	# Setup physics
	collision_layer = 4  # Item layer
	collision_mask = 1 | Shore.LAYER  # The world, and the water's edge: out there it's out of reach
	gravity_scale = 1.0
	linear_damp = 2.0
	angular_damp = 2.0

	# Create pickup detection area
	_create_pickup_area()


func _create_pickup_area() -> void:
	pickup_area = Area3D.new()
	pickup_area.collision_layer = 0
	pickup_area.collision_mask = 2  # Detect characters

	var area_collision = CollisionShape3D.new()
	var sphere = SphereShape3D.new()
	sphere.radius = pickup_radius
	area_collision.shape = sphere
	pickup_area.add_child(area_collision)

	pickup_area.body_entered.connect(_on_body_entered)
	add_child(pickup_area)


# On the physics' fixed ticks, as the bodies that touch it move.
func _physics_process(delta: float) -> void:
	pickup.think(delta)


func _on_body_entered(body: Node3D) -> void:
	_toucher = body
	pickup.touched()
	_toucher = null


# The pickup brain's body.

func toucher_alive() -> bool:
	return not _toucher.get("is_dead")


## The player takes it, dropping what they held; nobody else does.
func give() -> bool:
	if not (_toucher.is_in_group("player") and _toucher.has_method("pickup_item")):
		return false
	# Defer: this runs inside the Area3D body_entered physics callback, where
	# reparenting nodes and toggling monitoring is illegal. Run it at idle.
	_toucher.pickup_item.call_deferred(self)
	return true


## Wanderyn's pickups don't come back: a dropped one is dropped where the player was.
func respawn_time() -> float:
	return 0.0


## equipped() makes it the player's, a moment later.
func disappear() -> void:
	pass


func reappear() -> void:
	pass


func use() -> void:
	# Override in subclasses
	pass


func equipped(new_owner: Node3D, silent: bool = false) -> void:
	owner_entity = new_owner
	if pickup.available: # held without a touch: carried from the last level
		pickup.taken()

	# Disable physics and pickup detection
	freeze = true
	if pickup_area:
		pickup_area.monitoring = false

	# Play pickup sound
	if not silent:
		_play_sound(pickup_sound)

	picked_up.emit(new_owner)


func dropped() -> void:
	owner_entity = null
	pickup.dropped()  # and a second before it can be picked up again

	# Re-enable physics and pickup detection
	freeze = false
	if pickup_area:
		pickup_area.monitoring = true


func _play_sound(path: String) -> void:
	var stream = load(path) as AudioStream
	if stream:
		var audio = AudioStreamPlayer3D.new()
		audio.stream = stream
		audio.volume_db = 0.0
		audio.max_distance = 20.0
		audio.bus = "SFX"
		add_child(audio)
		audio.play()
		audio.finished.connect(func(): audio.queue_free())
