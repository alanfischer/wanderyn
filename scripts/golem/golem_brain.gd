extends "golem_brain_host.gd"
## What the golem does: stands till the player comes near, roars, then walks at them and, once
## close enough, throws rocks, a throw every two seconds at most; and it can't be hurt till its
## roar is over. One copy for every build: Godot runs this file as it is (scripts/golem.gd), and
## the calculator runs the C++ extern/lite-godot/tools/gdsub.py makes of it (native/wanderyn/golem_gen.h), as with
## the darkling.
##
## It only decides. Its host (golem_brain_host.gd, and the C++ gdsub writes from it) is the
## golem's body: what it sees (its target, how far) and what it does (moves, plays its
## animations, throws). Each think the game calls think() with the time since the last.
## Distances are metres, times seconds.

## What it is doing.
enum State { STAND, ROAR, WALK, THROW, DIE }

## Its animations: the first two loop, the others play once.
enum Anim { STANDING, WALKING, ROARING, THROWING }

const ATTACK_RANGE := 10.0  # throws from this near
const SPOT_RANGE := 10.0  # roars when the target comes this near
const THROW_AT := 0.7  # the rock leaves its hand this far into the throw
const THROW_COOLDOWN := 2.0  # and the next no sooner than this

var state: State = State.STAND
var has_spotted_target := false
var throw_cooldown := 0.0
var anim_started := false
var throw_time := 0.0
var rock_thrown := false


func think(dt: float) -> void:
	if throw_cooldown > 0.0:
		throw_cooldown -= dt
	if not has_target():
		target_player()
	match state:
		State.STAND:
			stand()
		State.ROAR:
			roaring(dt)
		State.WALK:
			walk(dt)
		State.THROW:
			throw(dt)


## A blow can land: it has roared, and is no longer roaring.
func can_be_hurt() -> bool:
	return has_spotted_target and state != State.ROAR


## Its throw hurts whoever it touches.
func attacking() -> bool:
	return state == State.THROW


## Dead: it does nothing more.
func fall() -> void:
	change_state(State.DIE)


func change_state(next: State) -> void:
	state = next
	anim_started = false
	throw_time = 0.0
	rock_thrown = false


## Still, till its target comes near: then it roars.
func stand() -> void:
	stop()
	animate(Anim.STANDING)
	if has_target() and not has_spotted_target and distance_to_target() < SPOT_RANGE:
		has_spotted_target = true
		change_state(State.ROAR)
		roar()


func roaring(dt: float) -> void:
	stop()
	face_target(dt)
	if not anim_started:
		anim_started = true
		play_once(Anim.ROARING)
	if animation_over():
		change_state(State.WALK)


## At the target till close enough to throw; there, it waits for the next throw.
func walk(dt: float) -> void:
	if not has_target():
		change_state(State.STAND)
		return
	if distance_to_target() < ATTACK_RANGE:
		if throw_cooldown <= 0.0:
			change_state(State.THROW)
			return
		stop()
		face_target(dt)
		animate(Anim.STANDING)
		return
	face_target(dt)
	walk_toward_target()
	animate(Anim.WALKING)


func throw(dt: float) -> void:
	stop()
	face_target(dt)
	if not anim_started:
		anim_started = true
		play_once(Anim.THROWING)
	throw_time += dt
	if not rock_thrown and throw_time >= THROW_AT:
		rock_thrown = true
		throw_rock()
		throw_cooldown = THROW_COOLDOWN
	if animation_over():
		change_state(State.WALK)
