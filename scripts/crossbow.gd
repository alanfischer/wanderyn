extends Weapon
class_name Crossbow
## Ranged weapon that fires arrows (bolts)
## Based on original Wanderyn crossbow - fires straight bolts with splash damage (scripts/bolt.gd)

const Bolt := preload("res://scripts/bolt.gd")


# Its swing and blow for the weapon brain (Weapon.use): the shot, then the bolt.

func swing() -> void:
	# Play fire animation if available
	if animation_player and animation_player.has_animation("fire"):
		animation_player.stop()
		animation_player.play("fire")
		animation_player.animation_finished.connect(_on_attack_finished, CONNECT_ONE_SHOT)
	else:
		# No animation: ready again after a short delay
		get_tree().create_timer(0.3).timeout.connect(attack.finished)

	# Play crossbow fire sound
	_play_fire_sound()


func strike() -> void:
	_fire_arrow()


func _fire_arrow() -> void:
	if owner_entity == null:
		return

	# From the crossbow, the way the camera looks
	var camera := owner_entity.get_node_or_null("Camera3D") as Node3D
	var view := camera if camera else owner_entity
	var bolt := Bolt.new()
	bolt.shooter = owner_entity
	bolt.brain.fire(global_position, -view.global_transform.basis.z)


func _play_fire_sound() -> void:
	# Original: xbow_fire1.ogg
	var path = "res://assets/sounds/xbow_fire1.ogg"
	if FileAccess.file_exists(path):
		_play_sound(path)
	else:
		# Fallback
		_play_sound("res://assets/sounds/sword_swing1.ogg")
