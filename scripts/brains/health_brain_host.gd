extends RefCounted
## What a health brain (health_brain.gd) does in Godot: its body (scripts/creature.gd), which each
## function here hands on to by the same name. extern/lite-godot/tools/gdsub.py --forward
## writes the same host, from this file, for the C++ it makes of health_brain.gd.

var body  # the creature



## Hurt, and alive: it turns on whoever hurt it.
func hit() -> void:
	body.hit()


## Its last blow.
func die() -> void:
	body.die()
