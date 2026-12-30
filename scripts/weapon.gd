@abstract
class_name Weapon
extends "res://addons/lite/thing.gd"
## A weapon: lies where it is till the player comes within reach, who then holds it, throwing down what they held; and
## used, swings and hurts whoever is near, or shoots. One copy for every build, as creature.gd: Godot runs this
## file as it is, and the GBA and the calculator its C++ (native/wanderyn/weapon_gen.h). How it looks and sounds in
## Godot is weapon_look.gd's. Metres and seconds.

enum Make { OAR, SWORD, CROSSBOW }

const OAR_DAMAGE := 1.0
const SWORD_DAMAGE := 2.0
const SWING_TIME := 0.725  # the oar's and the sword's attack animation: the next use waits for its end
const SHOT_TIME := 0.483  # the crossbow's fire animation
const BLOW_REACH := 1.5  # 60 of the original's units * 0.025: from the holder's chest to a body's middle
const CHEST := Vector3(0.0, 1.5, 0.0)
const MIDDLE := Vector3(0.0, 0.75, 0.0)

const GRAB_REACH := 1.6  # 1.2 from the side of whoever takes it, who is 0.4 round
const GRAB_LOW := 0.4  # to the nearest of them between here and there, over their feet
const GRAB_HIGH := 1.4
const RETAKE := 1.0  # let go, it can't be taken again for this long
const THROW_SPEED := 5.0
const DAMP := 2.0  # of its speed it loses this share a second, thrown
const HELD_AT := Vector3(0.3, -0.3, -0.5)  # from its holder's eye, as they look: to the right, down and ahead

@export var make: Make = Make.OAR
var damage := 0.0
var use_time := 0.0  # how long a use lasts
var shoots := false  # and hits nobody itself
var held := false
var holder: Node3D = null
var near := false  # the player is within reach, and was offered it as they came
var retake_wait := 0.0
var use_left := 0.0  # of the use under way


## Someone has come for it: they are to take() it, once they have let go of what they hold.
@abstract func offer(who: Node3D) -> void


## Held now, and out of the world; and let go, off at a velocity.
@abstract func taken() -> void
@abstract func thrown(velocity: Vector3) -> void


## A swing or a shot begins, to be seen and heard; is over; and a swing has met someone.
@abstract func swing() -> void
@abstract func rest() -> void
@abstract func thud() -> void


## The crossbow's bolt (bolt.gd), off from there, the way aim points (a metre long).
@abstract func shoot(from: Vector3, aim: Vector3) -> void


## Made what it is, once make is set.
func start() -> void:
	match make:
		Make.OAR:
			damage = OAR_DAMAGE
			use_time = SWING_TIME
		Make.SWORD:
			damage = SWORD_DAMAGE
			use_time = SWING_TIME
		Make.CROSSBOW:
			use_time = SHOT_TIME
			shoots = true


func tick(dt: float) -> void:
	if retake_wait > 0.0:
		retake_wait -= dt
	if use_left > 0.0:
		use_left -= dt
		if use_left <= 0.0:
			rest()
	if not held:
		look_for_taker()


## Offers itself as the player comes within reach, not while they stay there: thrown at their feet, it is taken again
## only once they have left it.
func look_for_taker() -> void:
	var who := player()
	var reached := here(who) and within_reach(who)
	if reached and not near and retake_wait <= 0.0:
		offer(who)
	near = reached


func within_reach(who: Node3D) -> bool:
	var way := place() - place_of(who)
	var up := way.y
	if up < GRAB_LOW:
		up = GRAB_LOW
	elif up > GRAB_HIGH:
		up = GRAB_HIGH
	return way.distance_to(Vector3(0.0, up, 0.0)) < GRAB_REACH


func take(who: Node3D) -> void:
	held = true
	holder = who
	taken()


## Thrown the way its holder faces, ahead (a metre long).
func let_go(ahead: Vector3) -> void:
	held = false
	holder = null
	near = true
	retake_wait = RETAKE
	thrown(ahead * THROW_SPEED)


## The holder uses it: a swing and its blow, or a shot from there along aim, unless one is under way.
func use(from: Vector3, aim: Vector3) -> void:
	if not held or use_left > 0.0:
		return
	use_left = use_time
	swing()
	if shoots:
		shoot(from, aim)
	else:
		blow()


## Everyone near enough to the holder is hurt.
func blow() -> void:
	var from := place_of(holder) + CHEST
	var landed := false
	var count := others()
	for i in range(count):
		var who := other(i)
		if in_open(who) and from.distance_to(place_of(who) + MIDDLE) < BLOW_REACH:
			hurt(who, damage, holder)
			landed = true
	if landed:
		thud()
