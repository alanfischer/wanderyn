extends PmoveCharacter3D
class_name Creature
## Base class for NPCs (soldiers, darklings, etc.)
##
## Provides health, movement, and animation support. Movement is pmove's GoldSrc
## walk: subclasses set the horizontal velocity they want in _think() and the
## base class steers pmove toward it, so gravity, stepping and sliding are pmove's.
## A full velocity write (a hop, a lunge) still lands as-is, like a knockback.

@export_group("Movement")
@export var walk_speed: float = 3.0
@export var run_speed: float = 8.0
@export var turn_speed: float = 5.0

@export_group("Physics")
@export var gravity_multiplier: float = 1.5
@export var friction: float = 0.5

## Its health: scripts/brains/health_brain.gd, which the calculator runs too (as the C++
## native/tools/gdsub.py makes of it). health, is_dead and damage_cooldown are the brain's.
var health_brain := preload("res://scripts/brains/health_brain.gd").new()

@export_group("Combat")
@export var health: float = 1.0:
	get:
		return health_brain.health
	set(value):
		health_brain.health = value
@export var target_distance: float = 2.0

var gravity: float = ProjectSettings.get_setting("physics/3d/default_gravity")
var target: Node3D = null
var is_dead: bool:
	get:
		return health_brain.dead
	set(value):
		health_brain.dead = value
var damage_cooldown: float:
	get:
		return health_brain.cooldown
	set(value):
		health_brain.cooldown = value
var _attacker: Node3D = null  # whoever's blow the health brain is weighing

@onready var animation_player: AnimationPlayer = null
@onready var mesh_instance: Node3D = null


func _ready() -> void:
	health_brain.body = self
	add_to_group("creatures")
	_find_components()
	_setup_collision()
	config = _make_movement_config()
	read_input = false
	super()


## pmove resizes the hull to stand_height, so it has to match the capsule
## _setup_collision made. Creatures never crouch, so the crouch hull is the same.
func _make_movement_config() -> MovementConfig:
	var cfg := MovementConfig.new()
	var height := cfg.stand_height
	for child in get_children():
		if child is CollisionShape3D:
			if child.shape is CapsuleShape3D:
				height = child.shape.height
			break
	cfg.stand_height = height
	cfg.crouch_height = height
	return cfg


func _find_components() -> void:
	# Find AnimationPlayer recursively (can be deeply nested in imported scenes)
	animation_player = _find_node_of_type(self, "AnimationPlayer")

	# Find mesh instance
	for child in get_children():
		if child is MeshInstance3D or child is Node3D:
			mesh_instance = child
			break


func _find_node_of_type(node: Node, type_name: String) -> Node:
	for child in node.get_children():
		if child.get_class() == type_name:
			return child
		var found = _find_node_of_type(child, type_name)
		if found:
			return found
	return null


func _setup_collision() -> void:
	# Create collision shape if not present
	if not has_node("CollisionShape3D"):
		var collision = CollisionShape3D.new()
		var capsule = CapsuleShape3D.new()
		capsule.radius = 0.3
		capsule.height = 1.5
		collision.shape = capsule
		collision.position.y = 0.75
		add_child(collision)

	collision_layer = 2  # NPC layer
	collision_mask = 3   # Collide with world (1) and other characters (2)


func _physics_process(delta: float) -> void:
	if is_dead:
		return

	health_brain.think(delta)

	_think(delta)
	# Collision off means hidden (a darkling waiting to drop in): nothing to walk on.
	if collision_mask != 0:
		_steer_toward_velocity()
		super(delta)
	_check_attack_collision()


## Turn the horizontal velocity _think() asked for into pmove input: wish that way
## at exactly that speed, so ground friction and acceleration settle on it.
func _steer_toward_velocity() -> void:
	config.gravity = gravity * gravity_multiplier
	var wish := Vector3(velocity.x, 0, velocity.z)
	var speed := wish.length()
	if speed < 0.01:
		move_input = Vector2.ZERO
		return
	config.max_speed = speed
	var local := Basis(Vector3.UP, rotation.y).inverse() * (wish / speed)
	move_input = Vector2(local.x, local.z)


func _think(_delta: float) -> void:
	# Override in subclasses for AI behavior
	pass


func get_distance_to_target() -> float:
	if target == null:
		return INF
	# Horizontal distance only (ignore Y)
	var diff = target.global_position - global_position
	return Vector2(diff.x, diff.z).length()


func face_target(delta: float) -> void:
	if target == null:
		return

	var direction = target.global_position - global_position
	direction.y = 0
	if direction.length() < 0.01:
		return
	direction = direction.normalized()

	var target_angle = atan2(direction.x, direction.z)
	rotation.y = lerp_angle(rotation.y, target_angle, turn_speed * delta)


func play_animation(anim_name: String, loop: bool = true) -> void:
	if animation_player == null:
		return

	if animation_player.has_animation(anim_name):
		var anim = animation_player.get_animation(anim_name)
		if anim:
			anim.loop_mode = Animation.LOOP_LINEAR if loop else Animation.LOOP_NONE
		if animation_player.current_animation != anim_name:
			animation_player.play(anim_name, 0.3)


func _check_attack_collision() -> void:
	# Check if we're being hit by an attacking creature
	for i in get_slide_collision_count():
		var collision = get_slide_collision(i)
		var collider = collision.get_collider()
		if collider and collider != self and collider.is_in_group("creatures"):
			# Don't take damage from same type (darklings don't hurt darklings, soldiers don't hurt soldiers)
			if (self is Darkling and collider is Darkling) or (self is Soldier and collider is Soldier):
				continue
			# Check if attacker is in an attacking state
			if collider.has_method("is_attacking") and collider.is_attacking():
				take_damage(1.0, collider)
				break  # Only take damage once per frame


func take_damage(amount: float, attacker: Node3D = null) -> void:
	# The health brain decides: a blow lands unless dead or within half a second of the last,
	# and then hit() or die() below.
	_attacker = attacker
	health_brain.hurt(amount)
	_attacker = null


## Hurt and alive (the health brain's): react to being attacked.
func hit() -> void:
	if _attacker:
		target = _attacker


func die() -> void:
	is_dead = true
	velocity = Vector3.ZERO

	# Disable collision immediately so player doesn't get stuck
	collision_layer = 0
	collision_mask = 0

	# Stop current animation and play death animation directly
	if animation_player:
		var death_anim = "dieBackward" if randf() > 0.5 else "dieForward"
		if not animation_player.has_animation(death_anim):
			death_anim = "dieForward" if death_anim == "dieBackward" else "dieBackward"
		if animation_player.has_animation(death_anim):
			var anim = animation_player.get_animation(death_anim)
			if anim:
				anim.loop_mode = Animation.LOOP_NONE
			animation_player.stop()
			animation_player.play(death_anim)
		else:
			animation_player.stop()

	# Remove after delay
	await get_tree().create_timer(5.0).timeout
	queue_free()


func set_target(new_target: Node3D) -> void:
	target = new_target


func find_player() -> Node3D:
	return get_tree().get_first_node_in_group("player")


## Apply a specific skin index to the creature's mesh
## skin_map: Dictionary of texture_name_pattern -> Array of replacement paths
## All textures use the same index for coordinated skins (matches original setMaterialSkin)
func apply_skin(skin_map: Dictionary, skin_index: int) -> void:
	var mesh_instances = _find_all_mesh_instances(self)

	for mesh_inst in mesh_instances:
		for surface_idx in mesh_inst.get_surface_override_material_count():
			var mat = mesh_inst.get_active_material(surface_idx)
			if mat == null:
				continue

			var new_mat = mat.duplicate()
			var changed = false

			if new_mat is StandardMaterial3D:
				var albedo_tex = new_mat.albedo_texture
				if albedo_tex and albedo_tex.resource_path:
					var tex_path = albedo_tex.resource_path.to_lower()
					for pattern in skin_map:
						if pattern.to_lower() in tex_path:
							var variants: Array = skin_map[pattern]
							if variants.size() > 0:
								# Use skin_index, wrapped to available variants
								var idx = skin_index % variants.size()
								var new_tex = load(variants[idx]) as Texture2D
								if new_tex:
									new_mat.albedo_texture = new_tex
									changed = true
									break

			if changed:
				mesh_inst.set_surface_override_material(surface_idx, new_mat)


## Apply random skin variation (original: setMaterialSkin(randomInt(0, getNumMaterialSkins())))
## num_skins: Total number of available skins
func randomize_skin(skin_map: Dictionary, num_skins: int) -> void:
	var skin_index = randi() % num_skins
	apply_skin(skin_map, skin_index)


func _find_all_mesh_instances(node: Node) -> Array[MeshInstance3D]:
	var result: Array[MeshInstance3D] = []
	if node is MeshInstance3D:
		result.append(node)
	for child in node.get_children():
		result.append_array(_find_all_mesh_instances(child))
	return result
