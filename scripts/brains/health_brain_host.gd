extends RefCounted
## What a health brain (health_brain.gd) does in Godot: its body (scripts/creature.gd), which each
## function here hands on to by the same name. native/src/creature.h is the same host for the C++
## that native/tools/gdsub.py makes of health_brain.gd, function for function.

var body  # the creature


func think(_dt: float) -> void:
	pass


## Hurt, and alive: it turns on whoever hurt it.
func hit() -> void:
	body.hit()


## Its last blow.
func die() -> void:
	body.die()
