extends Weapon
class_name Crossbow
## Ranged weapon that fires arrows (bolts)
## Based on original Wanderyn crossbow - fires straight bolts with splash damage

@export var arrow_speed: float = 25.0  # 200 original units * 0.125 scale
@export var arrow_damage: float = 4.0  # Original damage value
@export var splash_radius: float = 0.8  # 32 original units * 0.025 scale (box was -16 to +16)

const IMPACT_SOUND: AudioStream = preload("res://assets/sounds/mortarhit.ogg")

var arrow_scene: PackedScene = null


func _ready() -> void:
	super._ready()
	arrow_scene = load("res://assets/models/Arrow/arrow.glb") as PackedScene


func use() -> void:
	if is_attacking:
		return

	is_attacking = true

	# Play fire animation if available
	if animation_player and animation_player.has_animation("fire"):
		animation_player.stop()
		animation_player.play("fire")
		animation_player.animation_finished.connect(_on_attack_finished, CONNECT_ONE_SHOT)
	else:
		# No animation - reset attacking flag after a short delay
		get_tree().create_timer(0.3).timeout.connect(func(): is_attacking = false)

	# Play crossbow fire sound
	_play_fire_sound()

	# Fire arrow
	_fire_arrow()


func _fire_arrow() -> void:
	if owner_entity == null or arrow_scene == null:
		return

	# Create arrow as RigidBody3D - original had no gravity
	var arrow = RigidBody3D.new()
	arrow.collision_layer = 4  # Projectile layer
	arrow.collision_mask = 1 | 2  # World and characters
	arrow.gravity_scale = 0.0  # Original: setGravityAmount(0) - flies straight
	arrow.linear_damp = 0.0  # Original: setFriction(0)
	arrow.contact_monitor = true
	arrow.max_contacts_reported = 4
	arrow.continuous_cd = true  # Prevent tunneling through targets

	# Add arrow model
	var model = arrow_scene.instantiate()
	model.scale = Vector3(0.025, 0.025, 0.025)
	arrow.add_child(model)

	# Add collision shape
	var collision = CollisionShape3D.new()
	var sphere = SphereShape3D.new()
	sphere.radius = 0.05  # Small collision for bolt
	collision.shape = sphere
	arrow.add_child(collision)

	# Spawn from crossbow position, aim in camera direction
	var spawn_pos = global_position
	var direction: Vector3

	# Get camera for aiming direction
	var camera = owner_entity.get_node_or_null("Camera3D")
	if camera:
		direction = -camera.global_transform.basis.z
	else:
		direction = -owner_entity.global_transform.basis.z

	# Offset spawn slightly forward so it doesn't hit the crossbow
	spawn_pos += direction * 0.1

	# Place the arrow before adding it to the scene. Entering the tree hands the
	# physics server its transform immediately, whereas moving it afterwards is a
	# queued notification that a physics tick in between can overwrite, sending
	# the arrow off from the world origin. The root's transform is identity, so
	# local here is global.
	arrow.transform = Transform3D(Basis.IDENTITY, spawn_pos)
	if direction.length() > 0.01:
		arrow.transform = arrow.transform.looking_at(spawn_pos + direction, Vector3.UP)

	get_tree().root.add_child(arrow)

	# Rotate model so arrow tip points forward (-Z in parent space)
	# The arrow model's tip points along +Y, rotate -90 on X to point it along -Z
	model.rotation.x = deg_to_rad(-90)

	arrow.linear_velocity = direction * arrow_speed

	# Connect collision signal
	arrow.body_entered.connect(_on_arrow_hit.bind(arrow))

	# Auto-destroy after 5 seconds. Bound to the arrow itself, so the connection
	# goes away with it when it hits something first.
	get_tree().create_timer(5.0).timeout.connect(arrow.queue_free)


func _on_arrow_hit(body: Node, arrow: RigidBody3D) -> void:
	if body == owner_entity:
		return

	var impact_pos = arrow.global_position

	# Direct damage to whatever was hit
	if body.has_method("take_damage"):
		body.take_damage(arrow_damage, owner_entity)

	# Splash damage - original did damage in a 32x32x32 box around impact
	var creatures = get_tree().get_nodes_in_group("creatures")
	for creature in creatures:
		if not is_instance_valid(creature):
			continue
		if creature == body:
			continue  # Already dealt direct damage
		var dist = creature.global_position.distance_to(impact_pos)
		if dist <= splash_radius:
			if creature.has_method("take_damage"):
				creature.take_damage(arrow_damage, owner_entity)

	# Also check player for splash (but not if player fired the arrow)
	var player = get_tree().get_first_node_in_group("player")
	if player and player != body and player != owner_entity and player.has_method("take_damage"):
		var dist = player.global_position.distance_to(impact_pos)
		if dist <= splash_radius:
			player.take_damage(arrow_damage, owner_entity)

	# Play impact sound and effect
	_play_impact_sound(impact_pos)

	# Destroy arrow
	arrow.queue_free()


func _play_fire_sound() -> void:
	# Original: xbow_fire1.ogg
	var path = "res://assets/sounds/xbow_fire1.ogg"
	if FileAccess.file_exists(path):
		_play_sound(path)
	else:
		# Fallback
		_play_sound("res://assets/sounds/sword_swing1.ogg")


func _play_impact_sound(at_position: Vector3) -> void:
	# Original: mortarhit.ogg
	var audio = AudioStreamPlayer3D.new()
	audio.stream = IMPACT_SOUND
	audio.volume_db = 6.0  # Original: setGain(2) ~ +6dB
	audio.max_distance = 20.0
	audio.bus = "SFX"
	get_tree().root.add_child(audio)
	audio.global_position = at_position
	audio.play()
	audio.finished.connect(audio.queue_free)

	# Spawn explosion sprite effect (original: CrossbowExplode, 16fps, scale 80, additive)
	# Original scale 80 * 0.025 = 2.0
	var frames = SpriteEffect.get_frames("res://assets/sprites/CrossbowExplode/crossbowExplode%03d.bmp", 15)
	SpriteEffect.spawn(get_tree().root, at_position, frames, 2.0, 16.0, 1.5, 1.0)
