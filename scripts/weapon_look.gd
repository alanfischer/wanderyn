class_name WeaponLook
extends Weapon
## A weapon as Godot shows it: its scenes' script (oar.tscn, sword.tscn, crossbow.tscn), on weapon.gd, which is what
## it does. Here are its animations, its sounds, and its body, which physics moves while nobody holds it.

@export var equipped_scale: float = 0.5

const PICKUP_SOUND: AudioStream = preload("res://assets/sounds/gunpickup2.ogg")
const FIRE_SOUND: AudioStream = preload("res://assets/sounds/xbow_fire1.ogg")

var animation_player: AnimationPlayer = null
var original_scale: Vector3


func _ready() -> void:
	start()
	original_scale = scale
	collision_layer = 4  # Item layer
	collision_mask = 1 | Shore.LAYER  # The world, and the water's edge: out there it's out of reach
	linear_damp = DAMP
	angular_damp = 2.0
	var players := find_children("*", "AnimationPlayer", true, false)
	if not players.is_empty():
		animation_player = players[0]


## The player takes it a moment later, when nothing is in the middle of a tick.
func offer(who: Node3D) -> void:
	who.pickup_item.call_deferred(self)


func taken() -> void:
	freeze = true
	scale = original_scale * equipped_scale
	_play("hold")


func thrown(velocity: Vector3) -> void:
	scale = original_scale
	freeze = false
	linear_velocity = velocity


func sound_taken() -> void:
	CreatureLook.sound(self, PICKUP_SOUND)


func swing() -> void:
	if shoots:
		_play("fire")
		CreatureLook.sound(self, FIRE_SOUND)
	else:
		_play("attack")
		sound_swung()


func sound_swung() -> void:
	CreatureLook.sound(self, load("res://assets/sounds/sword_swing%d.ogg" % randi_range(1, 6)))


func rest() -> void:
	if held:
		_play("hold")


func thud() -> void:
	CreatureLook.sound(self, load("res://assets/sounds/cbar_hitbod%d.ogg" % randi_range(1, 3)))


func shoot(from: Vector3, aim: Vector3) -> void:
	BoltLook.new().fire(from, aim, holder)


func _play(anim: String) -> void:
	if animation_player and animation_player.has_animation(anim):
		animation_player.stop()
		animation_player.play(anim)
