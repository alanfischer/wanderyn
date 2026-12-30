@abstract
extends RefCounted
## In place of lite-godot's actor: it senses what a scenario says it does, and writes down what the script has it
## do. creature_trace.cpp has the same one for the C++.

var global_position := Vector3.ZERO
var velocity := Vector3.ZERO
var visible := true
var on_floor := true
var solid := true
var weightless := false

var people := {}  # name -> { node, kind, at, alive, attacking }
var sense := {}  # what a flag or a number is
var ahead := Vector3(0.0, 0.0, 1.0)
var touching: Array = []
var chances: Array = []  # what random() gives, in turn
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


func tick(_dt: float) -> void:
	pass


func move(dt: float) -> void:
	note("move %.3f" % dt)


func on_wall() -> bool:
	return sense.get("wall", 0.0) != 0.0


func touched() -> int:
	return touching.size() if solid else 0


func touched_at(i: int) -> Node3D:
	return known(touching[i])


func turn_toward(way: Vector3, rate: float, dt: float) -> void:
	note("turn_toward %s at %.3f for %.3f" % [text(way), rate, dt])


func facing() -> Vector3:
	return ahead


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


func attacks(who: Node3D) -> bool:
	return people[named(who)].attacking


func hurt(who: Node3D, amount: float) -> void:
	note("hurt %s %.3f" % [named(who), amount])


func clear_line(_from: Vector3, _to: Vector3) -> bool:
	return sense.get("sees", 0.0) != 0.0


func animate(anim: int) -> void:
	note("animate " + self.Anim.keys()[anim])


func animate_once(anim: int) -> void:
	note("animate_once " + self.Anim.keys()[anim])


func animation_over() -> bool:
	return sense.get("over", 0.0) != 0.0


func animation_time() -> float:
	return sense.get("time", 0.0)


func leave() -> void:
	note("leave")


static func flat(v: Vector3) -> Vector3:
	return Vector3(v.x, 0.0, v.z)


func random(from: float, _to: float) -> float:
	if chances.is_empty():
		return from
	chances.push_back(chances.pop_front())
	return chances.back()
