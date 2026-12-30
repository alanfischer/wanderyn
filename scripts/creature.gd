@abstract
class_name Creature
extends "res://addons/lite/actor.gd"
## A creature: its health, who it goes for, and how a blow, a touch and its death go. One copy
## for every build: Godot runs this file as it is, and the GBA and the calculator the C++ that
## extern/lite-godot/tools/gdsub.py makes of it and of what extends it (native/wanderyn/*_gen.h), so it
## keeps to gdsub's subset of GDScript. What it sees and does the world by is its actor
## (addons/lite/actor.gd). Metres and seconds.
##
## soldier.gd, darkling.gd and golem.gd extend it, shared too. How each looks and sounds in Godot is a script on
## top (soldier_look.gd, darkling_look.gd, golem_look.gd), which defines what is abstract here.

## What everyone is, by their kind().
enum Kind { PLAYER, SOLDIER, DARKLING, GOLEM, FROG }

## What a creature can be seen doing: animate() loops one, animate_once() plays one through.
enum Anim { STANDING, WALKING, RUNNING, CHARGING, TALKING, ROLLING, STANDING_UP, STRIKING, LEAPING, ROARING, THROWING, FALLING }

const HURT_WAIT := 0.5  # no blow lands for this long after one
const TOUCH_DAMAGE := 1.0  # by whoever is attacking() and touches it
const GONE_AFTER := 5.0  # a body lies this long
const TURN_SPEED := 5.0
const EYES := Vector3(0.0, 0.5, 0.0)  # over its feet, to see and be seen by

var health := 1.0
var is_dead := false
var hurt_wait := 0.0
var dead_for := 0.0
var target: Node3D = null


@abstract func kind() -> int


## What it does this tick: sets its velocity, which tick() then moves it at.
@abstract func think(dt: float) -> void


## Hurt, and alive; dead, as it starts to fall. To be heard, and tidied after.
@abstract func pained() -> void
@abstract func died() -> void


func tick(dt: float) -> void:
	if is_dead:
		lie(dt)
		return
	if hurt_wait > 0.0:
		hurt_wait -= dt
	think(dt)
	move(dt)
	feel_touches()


## Whoever touches it now is hurt.
func attacking() -> bool:
	return false


## Hurt by whoever is attacking and touches it, but its own kind.
func feel_touches() -> void:
	var others := touched()
	for i in range(others):
		var who := touched_at(i)
		if kind_of(who) != kind() and attacks(who):
			take_damage(TOUCH_DAMAGE, who)
			return


## A blow: true if it landed. It turns on whoever struck it.
func take_damage(amount: float, attacker: Node3D) -> bool:
	if is_dead or hurt_wait > 0.0:
		return false
	health -= amount
	hurt_wait = HURT_WAIT
	if health <= 0.0:
		die()
		return true
	if attacker != null:
		target = attacker
	pained()
	return true


func die() -> void:
	is_dead = true
	velocity = Vector3.ZERO
	solid = false
	animate_once(Anim.FALLING)
	died()


## Dead, till it is gone.
func lie(dt: float) -> void:
	dead_for += dt
	if dead_for >= GONE_AFTER:
		leave()


# Ways to move and see, for what extends this.

## The way from its feet to someone's.
func way_to(who: Node3D) -> Vector3:
	return place_of(who) - global_position


## How far someone is, across the ground.
func distance_to(who: Node3D) -> float:
	return flat(way_to(who)).length()


func sees(who: Node3D) -> bool:
	return clear_line(global_position + EYES, place_of(who) + EYES)


func face(who: Node3D, dt: float) -> void:
	turn_toward(way_to(who), TURN_SPEED, dt)


## Across the ground at a velocity; its rise or fall stays its own.
func go(across: Vector3) -> void:
	velocity += flat(across) - flat(velocity)


func stop() -> void:
	velocity -= flat(velocity)
