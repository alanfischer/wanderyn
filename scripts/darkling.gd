@abstract
class_name Darkling
extends "creature.gd"
## A darkling: waits unseen till someone comes near, falls from the sky as a meteor and rolls at them,
## stands up, then chases, strikes and leaps. One copy for every build, as creature.gd: Godot runs this
## file as it is, and the GBA and the calculator its C++ (native/wanderyn/darkling_gen.h). How it looks and
## sounds in Godot is darkling_look.gd's.

## What it is doing.
enum State { SPAWN, WAIT, ROLL, ROLL_TO_STAND, IDLE, CHASE, ATTACK, JUMP }

const HEALTH := 2.0
const WALK_SPEED := 1.75  # 14 of the original's units a second * 0.125

const DETECTION := 5.5  # notices from this far, and gives up past it unseen
const NEAR := 2.0  # wakes this near, seen or not

const SPAWN_ABOVE := 10.0  # it falls from this far over where it waited
const SPAWN_ASIDE := 5.0  # and this far to one side
const ROLL_SPEED := 20.0
const ROLL_DIVE := 0.3  # of its way is down, at least
const ROLL_DAMAGE := 1.0
const ROLL_TIMEOUT := 3.0  # a roll ends by this long
const LANDED := 0.5  # a roll ends this near its spawn's height
const BOUNCE := 2.0  # back from what it hit

const ATTACK_RANGE := 1.5  # strikes this near (60 of the original's units)
const JUMP_MIN := 1.5  # leaps from this far
const JUMP_MAX := 1.75  # to this far
const LEAP_SPEED := 5.25  # three times its walk
const LEAP_RISE := 4.0
const STRIKE_REACH := 2.25  # a blow lands this near, its range and a half
const STRIKE_AT := 0.5  # a strike lands this far into its animation
const STRIKE_DAMAGE := 1.0

var doing: State = State.SPAWN
var act_normal := false  # hunting: after landing, or once roused
var spawn := Vector3.ZERO
var roll_time := 0.0
var rising := false
var has_landed := false  # never rolls again
var jump_started := false
var was_in_air := false
var attack_started := false
var attack_hit := false


## Who the map says it goes for first, if they're there and alive.
@abstract func first_target() -> Node3D


## Whom else it hunts, the player and the soldiers: how many there could be, and number i, null if they
## aren't there or alive.
@abstract func prey() -> int
@abstract func prey_at(i: int) -> Node3D


## A meteor about it, rumbling; the crash that ends that; and the sound of a strike.
@abstract func become_meteor() -> void
@abstract func crash() -> void
@abstract func swing() -> void


func kind() -> int:
	return Kind.DARKLING


## Where it stands now: from the sky (it waits hidden), or standing there.
func start(from_sky: bool) -> void:
	health = HEALTH
	spawn = global_position
	if from_sky:
		doing = State.SPAWN
	else:
		doing = State.IDLE
		act_normal = true


func think(dt: float) -> void:
	if not here(target):
		target = null
	if act_normal and target == null:
		target = player()
	match doing:
		State.SPAWN:
			doing = State.WAIT
		State.WAIT:
			waiting()
		State.ROLL:
			rolling(dt)
		State.ROLL_TO_STAND:
			getting_up()
		State.IDLE:
			idling(dt)
		State.CHASE:
			chasing(dt)
		State.ATTACK:
			striking()
		State.JUMP:
			leaping()


## Its roll, strike and leap hurt whoever they touch.
func attacking() -> bool:
	return doing == State.ROLL or doing == State.ATTACK or doing == State.JUMP


## Darklings don't hurt each other.
func take_damage(amount: float, attacker: Node3D) -> bool:
	if kind_of(attacker) == Kind.DARKLING:
		return false
	return super.take_damage(amount, attacker)


## Hidden, till its target (the one it was given, or the nearest) comes near.
func waiting() -> void:
	velocity = Vector3.ZERO
	visible = false
	solid = false
	choose_target()
	if target != null and flat(place_of(target) - spawn).length() < DETECTION:
		start_roll()


## The one it was given, or failing that the one it has, or the nearest of its prey.
func choose_target() -> void:
	var first := first_target()
	if first != null:
		target = first
	if target != null:
		return
	var nearest := 0.0
	for i in range(prey()):
		var who := prey_at(i)
		if who != null:
			var away := distance_to(who)
			if target == null or away < nearest:
				nearest = away
				target = who


## Shown, over its spawn and off to one side, and falling its own way.
func start_roll() -> void:
	if has_landed:
		doing = State.CHASE
		return
	visible = true
	solid = true
	var x := random(-1.0, 1.0)
	var z := random(-1.0, 1.0)
	global_position = spawn + Vector3(x, 0.0, z).normalized() * SPAWN_ASIDE + Vector3.UP * SPAWN_ABOVE
	weightless = true
	become_meteor()
	roll_time = 0.0
	doing = State.ROLL


func rolling(dt: float) -> void:
	roll_time += dt
	if target == null:
		end_roll()
		return
	var way := way_to(target).normalized()
	if way.y > -ROLL_DIVE:
		way = (flat(way) + Vector3.DOWN * ROLL_DIVE).normalized()
	velocity = way * ROLL_SPEED
	animate(Anim.ROLLING)
	if rolled_into_something() or global_position.y - spawn.y <= LANDED or roll_time > ROLL_TIMEOUT:
		end_roll()


## Met the ground, a wall or someone; and any of its prey it met is hurt.
func rolled_into_something() -> bool:
	var others := touched()
	for i in range(others):
		var who := touched_at(i)
		if kind_of(who) == Kind.PLAYER or kind_of(who) == Kind.SOLDIER:
			hurt(who, ROLL_DAMAGE)
	return others > 0 or on_floor or on_wall()


func end_roll() -> void:
	crash()
	weightless = false
	velocity = flat(-velocity.normalized()) * BOUNCE
	roll_time = 0.0
	rising = false
	doing = State.ROLL_TO_STAND


func getting_up() -> void:
	if not rising:
		rising = true
		animate_once(Anim.STANDING_UP)
		return
	if animation_over():
		has_landed = true
		act_normal = true
		doing = State.CHASE


func idling(dt: float) -> void:
	stop()
	animate(Anim.STANDING)
	if target == null:
		return
	face(target, dt)
	if act_normal or distance_to(target) < NEAR or sees(target):
		act_normal = true
		doing = State.CHASE


func chasing(dt: float) -> void:
	if target == null:
		doing = State.IDLE
		return
	var away := distance_to(target)
	face(target, dt)
	if away > DETECTION and not sees(target):
		act_normal = false
		doing = State.IDLE
		return
	if away < ATTACK_RANGE:
		doing = State.ATTACK
		return
	if away >= JUMP_MIN and away < JUMP_MAX:
		doing = State.JUMP
		return
	go(flat(way_to(target)).normalized() * WALK_SPEED)
	animate(Anim.WALKING)


func striking() -> void:
	stop()
	if not attack_started:
		attack_started = true
		attack_hit = false
		animate_once(Anim.STRIKING)
		swing()
		return
	if not attack_hit and animation_time() > STRIKE_AT:
		attack_hit = true
		hurt_target()
	if animation_over():
		attack_started = false
		doing = State.CHASE


func leaping() -> void:
	if not jump_started:
		jump_started = true
		was_in_air = false
		attack_hit = false
		animate_once(Anim.LEAPING)
		if target != null:
			velocity = flat(way_to(target).normalized()) * LEAP_SPEED + Vector3.UP * LEAP_RISE
		return
	if not on_floor:
		was_in_air = true
	if was_in_air and on_floor:
		if not attack_hit:
			attack_hit = true
			hurt_target()
		jump_started = false
		was_in_air = false
		doing = State.CHASE


## Its target, if a blow reaches them.
func hurt_target() -> void:
	if target != null and way_to(target).length() < STRIKE_REACH:
		hurt(target, STRIKE_DAMAGE)
