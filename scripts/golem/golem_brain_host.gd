extends RefCounted
## What the golem's brain (golem_brain.gd) sees and does in Godot: its body, the Golem
## (scripts/golem.gd), which each function here hands on to by the same name.
##
## extern/lite-godot/tools/gdsub.py --forward writes the same host for the C++ it makes of golem_brain.gd
## (in native/wanderyn/golem_gen.h), from this file: each function hands on to the C++ body's of the
## same name. Keep them to what only the game can know or do; what the golem decides belongs in
## golem_brain.gd, where both builds share it.

var body  # the Golem



# What it sees.

## A target.
func has_target() -> bool:
	return body.has_target()


## To the target, across the ground.
func distance_to_target() -> float:
	return body.distance_to_target()


## The animation it was told to play once has finished.
func animation_over() -> bool:
	return body.animation_over()


# What it does.

func target_player() -> void:
	body.target_player()


## Stops across the ground.
func stop() -> void:
	body.stop()


func face_target(dt: float) -> void:
	body.face_target(dt)


func walk_toward_target() -> void:
	body.walk_toward_target()


## Loops an animation (golem_brain.gd's Anim: standing or walking).
func animate(anim: int) -> void:
	body.animate(anim)


## Plays an animation once (golem_brain.gd's Anim: roaring or throwing).
func play_once(anim: int) -> void:
	body.play_once(anim)


## Its roar's sound.
func roar() -> void:
	body.roar()


## A rock from its hand at the target, with its sound.
func throw_rock() -> void:
	body.throw_rock()
