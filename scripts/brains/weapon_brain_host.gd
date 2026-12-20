extends RefCounted
## What a weapon's brain (weapon_brain.gd) sees and does in Godot: its body (scripts/weapon.gd),
## which each function here hands on to by the same name. native/src/item.h is the same host for
## the C++ that native/tools/gdsub.py makes of weapon_brain.gd, function for function.

var body  # the weapon


## Starts the swing: its animation and sound. The body calls the brain's finished() at its end.
func swing() -> void:
	body.swing()


## The blow: whoever is within reach hurt (or a bolt fired).
func strike() -> void:
	body.strike()
