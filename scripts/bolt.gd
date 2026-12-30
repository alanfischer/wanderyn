@abstract
class_name Bolt
extends "res://addons/lite/thing.gd"
## A crossbow's bolt: it flies straight from the bow, and bursts on the first thing it meets, hurting whoever it struck and
## whoever stands by. One copy for every build, as creature.gd: Godot runs this file as it is, and the GBA and
## the calculator its C++ (native/wanderyn/bolt_gen.h). How it looks and sounds in Godot is bolt_look.gd's. Based on the
## original's crossbow. Metres and seconds.

const SPEED := 25.0  # 200 of the original's units * 0.125
const DAMAGE := 4.0
const SPLASH := 0.8  # the original's box, 32 of its units * 0.025
const MUZZLE := 0.1  # it starts this far ahead, clear of the bow
const LIFE := 5.0  # and flies no longer than this

var in_flight := false
var age := 0.0
var shooter: Node3D = null  # it passes them by


## Off it goes, from there, straight. The build calls met() when it meets something.
@abstract func launch(from: Vector3, velocity: Vector3) -> void


## Gone, having met nothing; and its burst, and it is gone.
@abstract func vanish() -> void
@abstract func burst_open() -> void


## Shot from a place, the way aim points (a metre long).
func fire(from: Vector3, aim: Vector3, by: Node3D) -> void:
	shooter = by
	in_flight = true
	age = 0.0
	launch(from + aim * MUZZLE, aim * SPEED)


func tick(dt: float) -> void:
	if not in_flight:
		return
	age += dt
	if age >= LIFE:
		in_flight = false
		vanish()


## It met someone, or a wall or the ground (which are nobody to hurt).
func met(whom: Node3D) -> void:
	if not in_flight:
		return
	in_flight = false
	var count := others()
	for i in range(count):
		var who := other(i)
		if in_open(who) and (who == whom or place_of(who).distance_to(place()) <= SPLASH):
			hurt(who, DAMAGE, shooter)
	burst_open()
