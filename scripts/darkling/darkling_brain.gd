extends "darkling_brain_host.gd"
## What a darkling does: wait unseen till someone comes near, fall from the sky as a meteor and
## roll at them, stand up, then chase, strike and leap. One copy for every build: Godot runs this
## file as it is (scripts/darkling.gd), and the calculator runs the C++ native/tools/gdsub.py makes
## of it (native/src/darkling_gen.h, through native/src/darkling.h), as with the story.
##
## It only decides. Its host (darkling_brain_host.gd, and native/src/darkling.h for C++) is the
## darkling's body: what it sees (its target, how far, the ground) and what it does (moves, plays
## its animations, hurts). Each think the game calls think() with the time since the last.
## Distances are metres, times seconds.

## What it is doing.
enum State { SPAWN, WAIT, ROLL, ROLL_TO_STAND, IDLE, CHASE, ATTACK, JUMP, DEAD }

## The animations it loops (the rest its moves play once).
enum Anim { STANDING, WALKING }

const ATTACK_RANGE := 1.5  # strikes this near (60 of the original's units)
const JUMP_MIN := 1.5  # leaps from this far
const JUMP_MAX := 1.75  # to this far
const DETECTION := 5.5  # notices from this far, and gives up past it unseen
const NEAR := 2.0  # wakes this near, seen or not
const STRIKE_REACH := 2.25  # a blow lands this near, its range and a half
const STRIKE_AT := 0.5  # a strike lands this far into its animation
const ROLL_TIMEOUT := 3.0  # a roll ends by this long
const LANDED := 0.5  # a roll ends this near its spawn's height

var state: State = State.SPAWN
var act_normal := false  # hunting: after landing, or once roused
var roll_time := 0.0
var has_landed := false  # never rolls again
var jump_started := false
var was_in_air := false
var attack_started := false
var attack_hit := false


## From the sky (it waits hidden), or standing where it is.
func start(from_sky: bool) -> void:
	if from_sky:
		state = State.SPAWN
	else:
		state = State.IDLE
		act_normal = true


func think(dt: float) -> void:
	drop_dead_target()
	if act_normal and not has_target():
		target_player()
	match state:
		State.SPAWN:
			state = State.WAIT
		State.WAIT:
			wait()
		State.ROLL:
			roll(dt)
		State.ROLL_TO_STAND:
			roll_to_stand()
		State.IDLE:
			idle(dt)
		State.CHASE:
			chase(dt)
		State.ATTACK:
			attack()
		State.JUMP:
			jump()


## Its roll, strike and leap hurt whoever they touch.
func attacking() -> bool:
	return state == State.ROLL or state == State.ATTACK or state == State.JUMP


## Hidden, till its target (the one it was given, or the nearest) comes near.
func wait() -> void:
	hide_away()
	choose_target()
	if has_target() and target_distance_from_spawn() < DETECTION:
		start_roll()


func start_roll() -> void:
	if has_landed:
		state = State.CHASE
		return
	fall_from_sky()
	roll_time = 0.0
	state = State.ROLL


func roll(dt: float) -> void:
	roll_time += dt
	if not has_target():
		end_roll()
		return
	roll_toward_target()
	if rolled_into_something() or height_above_spawn() <= LANDED or roll_time > ROLL_TIMEOUT:
		end_roll()


func end_roll() -> void:
	land()
	roll_time = 0.0
	state = State.ROLL_TO_STAND


func roll_to_stand() -> void:
	if animation_over():
		has_landed = true
		act_normal = true
		state = State.CHASE
		return
	stand_up()


func idle(dt: float) -> void:
	stop()
	animate(Anim.STANDING)
	if not has_target():
		return
	var dist := distance_to_target()
	face_target(dt)
	if dist < NEAR or sees_target() or act_normal:
		act_normal = true
		state = State.CHASE


func chase(dt: float) -> void:
	if not has_target():
		state = State.IDLE
		return
	var dist := distance_to_target()
	face_target(dt)
	if dist > DETECTION and not sees_target():
		act_normal = false
		state = State.IDLE
		return
	if dist < ATTACK_RANGE:
		state = State.ATTACK
		return
	if dist >= JUMP_MIN and dist < JUMP_MAX:
		state = State.JUMP
		return
	walk_toward_target()
	animate(Anim.WALKING)


func attack() -> void:
	stop()
	if not attack_started:
		attack_started = true
		attack_hit = false
		strike()
		return
	if not attack_hit and animation_time() > STRIKE_AT:
		attack_hit = true
		hurt_target(STRIKE_REACH)
	if animation_over():
		attack_started = false
		state = State.CHASE


func jump() -> void:
	if not jump_started:
		jump_started = true
		was_in_air = false
		attack_hit = false
		leap()
		return
	if not on_ground():
		was_in_air = true
	if was_in_air and on_ground():
		if not attack_hit:
			attack_hit = true
			hurt_target(STRIKE_REACH)
		jump_started = false
		was_in_air = false
		state = State.CHASE
