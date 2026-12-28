extends RigidBody3D
## A crossbow's bolt in flight: the body of scripts/brains/crossbow_brain.gd, which decides what it
## does (and which the native builds run too, on a body of their own). Based on the original
## Wanderyn crossbow: straight, with splash damage.

const ARROW: PackedScene = preload("res://assets/models/Arrow/arrow.glb")
const IMPACT_SOUND: AudioStream = preload("res://assets/sounds/mortarhit.ogg")

var brain := preload("res://scripts/brains/crossbow_brain.gd").new()
var shooter: Node3D  # it passes them by

var _model: Node3D
var _targets: Array[Node] = []
var _met: Node = null


func _init() -> void:
	brain.body = self
	collision_layer = 4  # Projectile layer
	collision_mask = 1 | 2  # World and characters
	gravity_scale = 0.0  # Original: setGravityAmount(0) - flies straight
	linear_damp = 0.0  # Original: setFriction(0)
	contact_monitor = true
	max_contacts_reported = 4
	continuous_cd = true  # Prevent tunneling through targets

	_model = ARROW.instantiate()
	_model.scale = Vector3(0.025, 0.025, 0.025)
	add_child(_model)

	var collision := CollisionShape3D.new()
	var sphere := SphereShape3D.new()
	sphere.radius = 0.05  # Small collision for bolt
	collision.shape = sphere
	add_child(collision)

	body_entered.connect(_on_body_entered)


func _physics_process(delta: float) -> void:
	brain.think(delta)


func _on_body_entered(body: Node) -> void:
	if body == shooter:
		return
	_met = body
	_targets = get_tree().get_nodes_in_group("creatures")
	brain.met(global_position)


# The brain's body.

func launch(from: Vector3, velocity: Vector3) -> void:
	# Place the bolt before adding it to the scene. Entering the tree hands the
	# physics server its transform immediately, whereas moving it afterwards is a
	# queued notification that a physics tick in between can overwrite, sending
	# the bolt off from the world origin. The root's transform is identity, so
	# local here is global.
	transform = Transform3D(Basis.IDENTITY, from)
	if velocity.length() > 0.01:
		transform = transform.looking_at(from + velocity, Vector3.UP)
	shooter.get_tree().root.add_child(self)

	# The arrow model's tip points along +Y: rotate -90 on X to point it along -Z, forward
	_model.rotation.x = deg_to_rad(-90)
	linear_velocity = velocity


func targets() -> int:
	return _targets.size()


func target_here(i: int) -> bool:
	return is_instance_valid(_targets[i]) and _targets[i].has_method("take_damage") and not _targets[i].is_dead


func target_at(i: int) -> Vector3:
	return _targets[i].global_position


func struck(i: int) -> bool:
	return _targets[i] == _met


func hurt(i: int, damage: float) -> void:
	_targets[i].take_damage(damage, shooter if is_instance_valid(shooter) else null)


func vanish() -> void:
	queue_free()


func explode(at: Vector3) -> void:
	# Original: mortarhit.ogg
	var audio := AudioStreamPlayer3D.new()
	audio.stream = IMPACT_SOUND
	audio.volume_db = 6.0  # Original: setGain(2) ~ +6dB
	audio.max_distance = 20.0
	audio.bus = "SFX"
	get_tree().root.add_child(audio)
	audio.global_position = at
	audio.play()
	audio.finished.connect(audio.queue_free)

	# Spawn explosion sprite effect (original: CrossbowExplode, 16fps, scale 80, additive)
	# Original scale 80 * 0.025 = 2.0
	var frames := SpriteEffect.get_frames("res://assets/sprites/CrossbowExplode/crossbowExplode%03d.bmp", 15)
	SpriteEffect.spawn(get_tree().root, at, frames, 2.0, 16.0, 1.5, 1.0)

	queue_free()
