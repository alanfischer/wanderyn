extends RefCounted
## What a weapon's brain (weapon_brain.gd) sees and does in Godot: its body (scripts/weapon.gd),
## which each function here hands on to by the same name. extern/lite-godot/tools/gdsub.py --forward writes
## the same host, from this file, for the C++ it makes of weapon_brain.gd.

var body  # the weapon


## Starts the swing: its animation and sound. The body calls the brain's finished() at its end.
func swing() -> void:
	body.swing()


## The blow: whoever is within reach hurt (or a bolt fired).
func strike() -> void:
	body.strike()
