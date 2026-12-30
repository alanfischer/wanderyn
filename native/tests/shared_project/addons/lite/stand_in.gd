@abstract
extends RefCounted
## What the stand-in actor and thing share, in place of what lite-godot's know of everyone else: it senses what a scenario
## says it does, and writes down what the script has it do. trace.h has the same for the C++.

var people := {}  # name -> { node, kind, at, alive, attacking, open }
var did := ""


func note(what: String) -> void:
	did += " " + what + ";"


static func text(v: Vector3) -> String:
	return "%.3f %.3f %.3f" % [v.x, v.y, v.z]


func named(who: Node3D) -> String:
	for n: String in people:
		if people[n].node == who:
			return n
	return "nobody"


func known(n: String) -> Node3D:
	return people[n].node if n in people else null


## A line about someone; false if it isn't one.
func tell_of(w: PackedStringArray) -> bool:
	match w[0]:
		"someone":
			var node := known(w[1])
			people[w[1]] = { node = node if node else Node3D.new(), kind = load("res://scripts/creature.gd").Kind[w[2]],
					at = Vector3(float(w[3]), float(w[4]), float(w[5])), alive = true, attacking = false, open = true }
		"alive", "attacking", "open":
			people[w[1]][w[0]] = w[2] == "1"
		_:
			return false
	return true


func tick(_dt: float) -> void:
	pass


func here(who: Node3D) -> bool:
	return who != null and people[named(who)].alive


func player() -> Node3D:
	for n: String in people:
		if people[n].kind == 0:
			return people[n].node if people[n].alive else null
	return null


func place_of(who: Node3D) -> Vector3:
	return people[named(who)].at if who else Vector3.ZERO


func kind_of(who: Node3D) -> int:
	return people[named(who)].kind if who else -1


func others() -> int:
	return people.size()


func other(i: int) -> Node3D:
	return people.values()[i].node
