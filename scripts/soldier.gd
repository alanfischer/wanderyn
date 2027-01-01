@abstract
class_name Soldier
extends "creature.gd"
## A soldier, who follows the story: walks or runs to the point he is sent to, talks while his line lasts, and
## goes for whoever hurts him. One copy for every build, as creature.gd: Godot runs this file as it is, and
## the GBA and the calculator its C++ (native/wanderyn/soldier_gen.h). How he looks and sounds in Godot is
## soldier_look.gd's.

## What he is doing.
enum State { IDLE, WALK, RUN, TALK, COMBAT }

# As fast as his feet go in his animations, or they slide (tools/test_soldier_stride.gd): the original's 1.625 and
# 4.75 were three times and twice that.
const WALK_SPEED := 0.5625  # the ground's friction keeps him to about 0.5
const RUN_SPEED := 2.375
const ARRIVAL := 0.75  # stops this near where he is sent: Bob, at his last point, in reach of the darkling there
const RUN_FROM := 2.0  # and runs from further off than this
const SWORD_REACH := 2.0  # nearer than this he swings, further off he runs at them

# His way there bends like a person's, not a ruler's: he bears off the straight line a little, to a side and by as much as
# each trip has him, his heading swings gently either side of that as he goes, and he straightens up to come in square.
const LEAN := 0.15  # most he bears off it, as a slope across his way (about 8.5 degrees)
const SWAY := 0.1  # how far his heading swings either side of his lean, as a slope
const SWAY_EVERY := 96  # metres he goes for his heading to swing a slope of one
const SWING := 19.2  # so a swing from one side to the other takes this many metres: 2 * SWAY * SWAY_EVERY
const STRAIGHTEN := 8  # metres: nearer than this his bend closes, in step with how near he is
const SHARP_TURN := 1.0  # his facing this far from his way (60 degrees, between the two unit vectors) slows him to a walk

var doing: State = State.IDLE
var way_point := Vector3.ZERO  # where he is sent, while he walks or runs
var is_hostile := false  # to his target, who hurt him
var swinging := false
var lean := 0.0  # this trip's: how far he bears off to his right (less than 0, his left)
var swayed := 0.0  # metres into his heading's swing from one side to the other
var swaying_right := true


## His line can still be heard.
@abstract func is_speaking() -> bool


## Standing or talking: minds whoever he is told to face.
@abstract func attend(dt: float) -> void


## The sound of his sword.
@abstract func swing() -> void


func kind() -> int:
	return Kind.SOLDIER


# What the story has him do.

func walk_to(place: Vector3) -> void:
	way_point = place
	doing = State.WALK
	lean = random(-LEAN, LEAN)
	swayed = random(0.0, SWING)


## Stands and talks, till he is no longer speaking.
func talk() -> void:
	doing = State.TALK


func think(dt: float) -> void:
	if not here(target):
		target = player()
		is_hostile = false
	match doing:
		State.IDLE:
			stop()
			animate(Anim.STANDING)
			attend(dt)
		State.WALK:
			walking(dt)
		State.RUN:
			running(dt)
		State.TALK:
			talking(dt)
		State.COMBAT:
			fighting(dt)


func walking(dt: float) -> void:
	var away := flat(way_point - global_position).length()
	if away < ARRIVAL:
		doing = State.IDLE
	elif away > RUN_FROM:
		doing = State.RUN
	else:
		head_for(away, WALK_SPEED, dt)
		animate(Anim.WALKING)


func running(dt: float) -> void:
	var away := flat(way_point - global_position).length()
	if away < ARRIVAL:
		doing = State.IDLE
	elif away < RUN_FROM:
		doing = State.WALK
	else:
		head_for(away, RUN_SPEED, dt)
		animate(Anim.RUNNING)


## Toward his way point, away across the ground, at speed: along his bent way, and where he faces, so he turns as he goes
## and a sharp turn slows him.
func head_for(away: float, speed: float, dt: float) -> void:
	var straight := flat(way_point - global_position).normalized()
	var right := Vector3(-straight.z, 0.0, straight.x)
	var bend := right * (lean + sway())
	if away < 1.0 * STRAIGHTEN:
		bend = bend * (away / STRAIGHTEN)
	var way := (straight + bend).normalized()
	turn_toward(way, TURN_SPEED, dt)
	var ahead := facing()
	if (ahead - way).length() > SHARP_TURN:
		speed = WALK_SPEED
	go(ahead * speed)
	keep_swaying(dt)


## His heading's swing now, as a slope to his right: from one side to the other and back, by how far he goes.
func sway() -> float:
	var across := swayed / SWAY_EVERY
	return across - SWAY if swaying_right else SWAY - across


func keep_swaying(dt: float) -> void:
	swayed += (flat(velocity) * dt).length()
	if swayed > SWING:
		swayed -= SWING
		swaying_right = not swaying_right


func talking(dt: float) -> void:
	stop()
	if not is_speaking():
		doing = State.IDLE
		return
	animate(Anim.TALKING)
	attend(dt)


## Runs at them, and swings at them once there.
func fighting(dt: float) -> void:
	if target == null or not is_hostile:
		doing = State.IDLE
		return
	face(target, dt)
	if distance_to(target) > SWORD_REACH:
		swinging = false
		go(way_to(target).normalized() * RUN_SPEED)
		animate(Anim.CHARGING)
		return
	stop()
	if not swinging or animation_over():
		swinging = true
		animate_once(Anim.STRIKING)
		swing()


## Neither the player's blows nor another soldier's hurt him. Whoever else strikes him, he goes for.
func take_damage(amount: float, attacker: Node3D) -> bool:
	if kind_of(attacker) == Kind.PLAYER or kind_of(attacker) == Kind.SOLDIER:
		return false
	var landed := super.take_damage(amount, attacker)
	if not is_dead and attacker != null:
		target = attacker
		is_hostile = true
		swinging = false
		doing = State.COMBAT
	return landed
