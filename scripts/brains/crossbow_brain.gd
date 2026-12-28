extends "crossbow_brain_host.gd"
## What a crossbow's bolt does, one of these to a bolt: it flies straight from the bow, and bursts
## on the first thing it meets, hurting whoever it struck and whoever stands by. One copy for every
## build, as pickup_brain.gd: Godot runs this (scripts/bolt.gd), and the GBA and the calculator its
## C++ (native/wanderyn/crossbow_gen.h).
##
## Its host (crossbow_brain_host.gd) is the bolt's body: how it moves and what it meets, who is
## there to be hurt, and its burst. Metres and seconds.

const SPEED := 25.0  # 200 of the original's units * 0.125
const DAMAGE := 4.0
const SPLASH := 0.8  # the original's box, 32 of its units * 0.025
const MUZZLE := 0.1  # it starts this far ahead, clear of the bow
const LIFE := 5.0  # and flies no longer than this

var flying := false
var age := 0.0


## Shot from a place, the way aim points (a unit vector).
func fire(from: Vector3, aim: Vector3) -> void:
	flying = true
	age = 0.0
	launch(from + aim * MUZZLE, aim * SPEED)


func think(dt: float) -> void:
	if not flying:
		return
	age += dt
	if age >= LIFE:
		flying = false
		vanish()


## It met something, there.
func met(at: Vector3) -> void:
	if not flying:
		return
	flying = false
	for i in range(targets()):
		if target_here(i) and (struck(i) or target_at(i).distance_to(at) <= SPLASH):
			hurt(i, DAMAGE)
	explode(at)
