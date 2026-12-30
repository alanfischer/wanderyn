@abstract
class_name Golem
extends "creature.gd"
## The golem: stands till the player comes near, roars, then walks at them and, once close enough,
## throws rocks, a throw every two seconds at most; and it can't be hurt till its roar is over. One copy
## for every build, as creature.gd: Godot runs this file as it is, and the GBA and the calculator its C++
## (native/wanderyn/golem_gen.h). How it looks and sounds in Godot is golem_look.gd's.

## What it is doing.
enum State { STAND, ROAR, WALK, THROW, DIE }

const HEALTH := 40.0
const HEIGHT := 4.0  # much taller than anyone else
const RADIUS := 0.4
const WALK_SPEED := 1.75  # 14 of the original's units a second * 0.125
const ATTACK_RANGE := 10.0  # throws from this near
const SPOT_RANGE := 10.0  # roars when the target comes this near
const THROW_AT := 0.7  # the rock leaves its hand this far into the throw
const THROW_COOLDOWN := 2.0  # and the next no sooner than this
const ROCK_SPEED := 25.0  # 200 of the original's units a second * 0.125
const ROCK_LIFE := 5.0  # and it is gone, if it meets nothing
const HAND_UP := 2.5  # its hand as it throws: this far over its feet,
const HAND_AHEAD := -1.0  # this far ahead of them
const HAND_ASIDE := -0.5  # and this far along its +X

var doing: State = State.STAND
var has_spotted_target := false
var throw_cooldown := 0.0
var anim_started := false
var throw_time := 0.0
var rock_thrown := false


## Its roar, to hear.
@abstract func roar() -> void


## A rock in the air, from there at a velocity, with its sound.
@abstract func launch_rock(from: Vector3, at_velocity: Vector3) -> void


func kind() -> int:
	return Kind.GOLEM


func start() -> void:
	health = HEALTH


func think(dt: float) -> void:
	if throw_cooldown > 0.0:
		throw_cooldown -= dt
	if not here(target):
		target = player()
	match doing:
		State.STAND:
			standing()
		State.ROAR:
			roaring(dt)
		State.WALK:
			walking(dt)
		State.THROW:
			throwing(dt)


## Its roar is under way: the story waits for it to finish.
func is_roaring() -> bool:
	return doing == State.ROAR


## A blow can land: it has roared, and is no longer roaring.
func can_be_hurt() -> bool:
	return has_spotted_target and doing != State.ROAR


func take_damage(amount: float, attacker: Node3D) -> bool:
	if not can_be_hurt():
		return false
	return super.take_damage(amount, attacker)


## Its throw hurts whoever it touches.
func attacking() -> bool:
	return doing == State.THROW


## It lies where it fell.
func die() -> void:
	super.die()
	change_state(State.DIE)


func lie(_dt: float) -> void:
	pass


func change_state(next: State) -> void:
	doing = next
	anim_started = false
	throw_time = 0.0
	rock_thrown = false


## Still, till its target comes near: then it roars.
func standing() -> void:
	stop()
	animate(Anim.STANDING)
	if target != null and not has_spotted_target and distance_to(target) < SPOT_RANGE:
		has_spotted_target = true
		change_state(State.ROAR)
		roar()


func roaring(dt: float) -> void:
	stop()
	if target != null:
		face(target, dt)
	if not anim_started:
		anim_started = true
		animate_once(Anim.ROARING)
	if animation_over():
		change_state(State.WALK)


## At the target till close enough to throw; there, it waits for the next throw.
func walking(dt: float) -> void:
	if target == null:
		change_state(State.STAND)
		return
	if distance_to(target) < ATTACK_RANGE:
		if throw_cooldown <= 0.0:
			change_state(State.THROW)
			return
		stop()
		face(target, dt)
		animate(Anim.STANDING)
		return
	face(target, dt)
	go(way_to(target).normalized() * WALK_SPEED)
	animate(Anim.WALKING)


func throwing(dt: float) -> void:
	stop()
	if target != null:
		face(target, dt)
	if not anim_started:
		anim_started = true
		animate_once(Anim.THROWING)
	throw_time += dt
	if not rock_thrown and throw_time >= THROW_AT:
		rock_thrown = true
		throw_rock()
		throw_cooldown = THROW_COOLDOWN
	if animation_over():
		change_state(State.WALK)


## From its hand, but aimed from its middle, or every throw would miss to the one side.
func throw_rock() -> void:
	if target == null:
		return
	var ahead := facing()
	var hand := global_position + Vector3.UP * HAND_UP + ahead * HAND_AHEAD + Vector3(ahead.z, 0.0, -ahead.x) * HAND_ASIDE
	var aim := place_of(target) + EYES - (global_position + Vector3.UP * HAND_UP)
	launch_rock(hand, aim.normalized() * ROCK_SPEED)
