class_name VRSwing
extends Node
## The oar or the sword in a hand that swings it: it hurts whoever its blade really meets, if it is going fast enough,
## once a swing. (On the desktop a click plays a swing, and weapon.gd's blow() hurts everyone near.) How hard is
## still weapon.gd's to say.

const FAST := 2.5  # the blade's tip, metres a second against the player's own way: a swing begins,
const SLOW := 1.2  # and is over
const ROOM := 0.12  # metres a body is wider than its hull, for its arms and its clothes

## For each weapon in a fist: how big, against its true size (the oar is 2.4 m long, the crossbow 1.2 m wide); where along
## it the hand is, and where its blade begins and ends, in its own metres, +Z ahead.
const HOLDS := {
	Weapon.Make.OAR: {size = 0.7, grip = Vector3(0.0, 0.0, -0.35), from = 0.3, to = 1.66},
	Weapon.Make.SWORD: {size = 1.0, grip = Vector3.ZERO, from = 0.11, to = 1.03},
	Weapon.Make.CROSSBOW: {size = 0.6, grip = Vector3(0.0, 0.0, -0.2), from = 0.0, to = 0.0},
}
## A blade in a fist: along the grip's -Z, its edge the way the knuckles face (the grip's -Y). A crossbow in a hand
## that points: along -Z, its top up.
const BLADE := Basis(Vector3.UP, Vector3.RIGHT, Vector3.FORWARD)
const STOCK := Basis(Vector3.LEFT, Vector3.UP, Vector3.FORWARD)

var _weapon: WeaponLook
var _player: CharacterBody3D
var _rig: VRRig
var _tip := Vector3.ZERO  # last tick, from the player's feet
var _known := false
var _swinging := false
var _struck: Array[Node3D] = []


## Puts a weapon in the right hand, and lets it be swung.
static func hold(weapon: WeaponLook, player: CharacterBody3D, rig: VRRig) -> void:
	var how: Dictionary = HOLDS[weapon.make]
	(rig.point if weapon.shoots else rig.fist).add_child(weapon)
	weapon.take(player)
	var turned := (STOCK if weapon.shoots else BLADE).scaled(Vector3.ONE * how.size)
	weapon.transform = Transform3D(turned, -(turned * how.grip))
	if weapon.shoots:
		return
	var swing := VRSwing.new()
	swing.name = "VRSwing"
	swing._weapon = weapon
	swing._player = player
	swing._rig = rig
	weapon.add_child(swing)


## Out of the hand again, thrown down or put by till the next level.
func _exit_tree() -> void:
	queue_free()


## A frame at a time, as the hand is seen to move: two physics ticks in one frame would find it still.
func _process(delta: float) -> void:
	var how: Dictionary = HOLDS[_weapon.make]
	var held := _weapon.global_transform
	var tip := held * Vector3(0.0, 0.0, how.to)
	# Against the player: walking, or turned by the stick, nobody swings it.
	var at := _rig.global_transform.affine_inverse() * tip
	var speed := (at - _tip).length() / delta if _known else 0.0
	_tip = at
	_known = true
	if not _swinging and speed > FAST:
		_swinging = true
		_struck.clear()
		_weapon.sound_swung()
	elif _swinging and speed < SLOW:
		_swinging = false
	if _swinging:
		_strike(held * Vector3(0.0, 0.0, how.from), tip)


func _strike(from: Vector3, to: Vector3) -> void:
	var landed := false
	for i in _weapon.others():
		var who := _weapon.other(i)
		if who in _struck or not _weapon.in_open(who) or not _meets(who, from, to):
			continue
		# One who can't be hurt just now may be before the swing is over.
		if who.has_method(&"take_damage") and who.take_damage(_weapon.damage, _player):
			_struck.append(who)
			landed = true
	if landed:
		_weapon.thud()
		_rig.knock(0.8, 0.09)


## Whether a blade from there to there is in someone: an actor's hull (addons/lite/actor.gd), a capsule on its feet.
static func _meets(who: Node3D, from: Vector3, to: Vector3) -> bool:
	var round_it: float = who.hull_radius
	var feet := who.global_position
	var nearest := Geometry3D.get_closest_points_between_segments(from, to,
		feet + Vector3.UP * round_it, feet + Vector3.UP * maxf(who.hull_height - round_it, round_it + 0.01))
	return nearest[0].distance_to(nearest[1]) < round_it + ROOM
