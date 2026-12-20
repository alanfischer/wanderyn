extends Item
class_name Weapon
## Melee weapon that can attack creatures

@export var damage: float = 1.0
@export var attack_range: float = 1.5  # ~60 units * 0.025 scale
@export var equipped_scale: float = 0.5

## A blow at a time: scripts/brains/weapon_brain.gd, which the calculator runs too (as the C++
## native/tools/gdsub.py makes of it). is_attacking is the brain's.
var attack := preload("res://scripts/brains/weapon_brain.gd").new()

var animation_player: AnimationPlayer = null
var is_attacking: bool:
	get:
		return attack.busy
	set(value):
		attack.busy = value
var original_scale: Vector3


func _ready() -> void:
	super._ready()
	attack.body = self
	original_scale = scale

	# Find animation player recursively in mesh hierarchy
	animation_player = _find_animation_player(self)


func _find_animation_player(node: Node) -> AnimationPlayer:
	for child in node.get_children():
		if child is AnimationPlayer:
			return child
		var found = _find_animation_player(child)
		if found:
			return found
	return null


func equipped(new_owner: Node3D, silent: bool = false) -> void:
	super.equipped(new_owner, silent)
	scale = original_scale * equipped_scale

	# Start hold animation
	if animation_player and animation_player.has_animation("hold"):
		animation_player.play("hold")


func dropped() -> void:
	super.dropped()
	scale = original_scale


func use() -> void:
	attack.use()


# The weapon brain's body.

func swing() -> void:
	# Play attack animation
	if animation_player and animation_player.has_animation("attack"):
		animation_player.play("attack")
		animation_player.animation_finished.connect(_on_attack_finished, CONNECT_ONE_SHOT)
		# Play swing sound
		_play_swing_sound()
	else:
		# No animation: the blow alone, over at once
		attack.finished()


func strike() -> void:
	_do_attack()


func _on_attack_finished(_anim_name: String) -> void:
	attack.finished()

	# Return to hold animation
	if animation_player and animation_player.has_animation("hold"):
		animation_player.play("hold")


func _do_attack() -> void:
	if owner_entity == null:
		return

	var hit_something = false

	# Use owner's position for attack origin
	var attack_origin = owner_entity.global_position + Vector3(0, 1.5, 0)  # Chest height

	# Get all bodies in attack range
	for body in get_tree().get_nodes_in_group("creatures"):
		if body == owner_entity:
			continue

		# Check distance to creature's center (not feet)
		var creature_center = body.global_position + Vector3(0, 0.75, 0)
		var dist = attack_origin.distance_to(creature_center)

		if dist < attack_range:
			if body.has_method("take_damage"):
				body.take_damage(damage, owner_entity)
				hit_something = true

	if hit_something:
		_play_hit_sound()


func _play_swing_sound() -> void:
	var sound_num = randi_range(1, 6)
	var path = "res://assets/sounds/sword_swing%d.ogg" % sound_num
	_play_sound(path)


func _play_hit_sound() -> void:
	var sound_num = randi_range(1, 3)
	var path = "res://assets/sounds/cbar_hitbod%d.ogg" % sound_num
	_play_sound(path)
