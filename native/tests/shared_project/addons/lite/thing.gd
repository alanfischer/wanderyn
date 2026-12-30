@abstract
extends "res://addons/lite/stand_in.gd"
## In place of lite-godot's thing. thing_trace.cpp has the same one for the C++.

var at := Vector3.ZERO


func place() -> Vector3:
	return at


## The player isn't an actor: nothing here hits them.
func in_open(who: Node3D) -> bool:
	return here(who) and people[named(who)].open and kind_of(who) != 0


func hurt(who: Node3D, amount: float, by: Node3D) -> void:
	note("hurt %s %.3f by %s" % [named(who), amount, named(by)])
