extends RigidBody3D
class_name Item
## Base class for pickupable items

signal picked_up(by: Node3D)

var owner_entity: Node3D = null
var is_equipped: bool = false
var mesh_instance: Node3D = null
var pickup_area: Area3D = null
var pickup_cooldown: float = 0.0

@export var pickup_sound: String = "res://assets/sounds/gunpickup2.ogg"
@export var pickup_radius: float = 1.0


func _ready() -> void:
	# Find mesh child
	for child in get_children():
		if child is Node3D and not child is CollisionShape3D and not child is Area3D:
			mesh_instance = child
			break

	# Setup physics
	collision_layer = 4  # Item layer
	collision_mask = 1   # Collide with world only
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


func _process(delta: float) -> void:
	if pickup_cooldown > 0:
		pickup_cooldown -= delta


func _on_body_entered(body: Node3D) -> void:
	if is_equipped:
		return

	if pickup_cooldown > 0:
		return

	if body.is_in_group("player") and body.has_method("pickup_item"):
		# Defer: this runs inside the Area3D body_entered physics callback, where
		# reparenting nodes and toggling monitoring is illegal. Run it at idle.
		body.pickup_item.call_deferred(self)


func use() -> void:
	# Override in subclasses
	pass


func equipped(new_owner: Node3D, silent: bool = false) -> void:
	owner_entity = new_owner
	is_equipped = true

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
	is_equipped = false

	# Re-enable physics and pickup detection
	freeze = false
	if pickup_area:
		pickup_area.monitoring = true

	# Cooldown before can be picked up again
	pickup_cooldown = 1.0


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
