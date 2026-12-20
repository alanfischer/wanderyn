extends RefCounted
## What a darkling's brain (darkling_brain.gd) sees and does in Godot: its body, the Darkling
## (scripts/darkling.gd), which each function here hands on to by the same name.
##
## native/src/darkling.h is the same host for the C++ that native/tools/gdsub.py makes of
## darkling_brain.gd: each function here has its twin there, by the same name, doing the same.
## Keep them to what only the game can know or do; what the darkling decides belongs in
## darkling_brain.gd, where both builds share it.

var body  # the Darkling


## The brain's own: darkling_brain.gd's.
func think(_dt: float) -> void:
	pass


# What it sees.

## A target, alive.
func has_target() -> bool:
	return body.has_target()


## To the target, across the ground.
func distance_to_target() -> float:
	return body.distance_to_target()


## From where it waits to the target, across the ground.
func target_distance_from_spawn() -> float:
	return body.target_distance_from_spawn()


## Nothing of the map between its eyes and the target's.
func sees_target() -> bool:
	return body.sees_target()


func on_ground() -> bool:
	return body.on_ground()


## Rolling: met the ground, a wall or someone, and hurt whoever it met.
func rolled_into_something() -> bool:
	return body.rolled_into_something()


func height_above_spawn() -> float:
	return body.height_above_spawn()


## The animation it was told to play once has finished.
func animation_over() -> bool:
	return body.animation_over()


## Seconds into the animation playing.
func animation_time() -> float:
	return body.animation_time()


# What it does.

## Forgets a target that has died.
func drop_dead_target() -> void:
	body.drop_dead_target()


func target_player() -> void:
	body.target_player()


## The target it was given, or failing that the nearest of the player and the soldiers.
func choose_target() -> void:
	body.choose_target()


## Unseen and untouchable, still.
func hide_away() -> void:
	body.hide_away()


## Shown, above its spawn and off to one side, a meteor about it, rumbling; no gravity.
func fall_from_sky() -> void:
	body.fall_from_sky()


## Rolls at the target, downward, fast.
func roll_toward_target() -> void:
	body.roll_toward_target()


## The roll's end: the meteor gone, gravity back, a bounce back.
func land() -> void:
	body.land()


## Plays its getting up, once.
func stand_up() -> void:
	body.stand_up()


## Stops across the ground.
func stop() -> void:
	body.stop()


func face_target(dt: float) -> void:
	body.face_target(dt)


func walk_toward_target() -> void:
	body.walk_toward_target()


## Loops an animation (darkling_brain.gd's Anim).
func animate(anim: int) -> void:
	body.animate(anim)


## A strike: plays it once, with its sound.
func strike() -> void:
	body.strike()


## A leap at the target: plays it once, and jumps.
func leap() -> void:
	body.leap()


## Hurts the target if it is within reach.
func hurt_target(reach: float) -> void:
	body.hurt_target(reach)
