extends "trace.gd"
## Plays creature scenarios (native/tests/creatures/*.scenario) through the game's shared creature scripts as
## Godot runs them (scripts/soldier.gd, darkling.gd, golem.gd, on creature.gd), over an actor that senses what each
## scenario says and writes down what the script has it do (shared_project/addons/lite/actor.gd): the same
## trace creature_trace.cpp writes for their C++. ./run.sh compares them.
##
##   godot --headless --path project --script creature_trace.gd -- out_dir scenario.scenario...
##
## The project is shared_project with the shared scripts in its scripts/. What a scenario's lines say is in
## creature_trace.cpp and trace.h.

const SOLDIER := """extends "res://scripts/soldier.gd"
func is_speaking() -> bool: return sense.get("speaking", 0.0) != 0.0
func attend(dt: float) -> void: note("attend %.3f" % dt)
func swing() -> void: note("swing")
func pained() -> void: note("pained")
func died() -> void: note("died")
"""
const DARKLING := """extends "res://scripts/darkling.gd"
var first := ""
func first_target() -> Node3D: return known(first) if here(known(first)) else null
func become_meteor() -> void: note("become_meteor")
func crash() -> void: note("crash")
func swing() -> void: note("swing")
func pained() -> void: note("pained")
func died() -> void: note("died")
"""
const GOLEM := """extends "res://scripts/golem.gd"
func roar() -> void: note("roar")
func launch_rock(from: Vector3, at_velocity: Vector3) -> void: note("launch_rock %s at %s" % [text(from), text(at_velocity)])
func pained() -> void: note("pained")
func died() -> void: note("died")
"""
const STATE := """
func state() -> String:
	return "%s at %s v %s health %.3f target %s%s%s%s%s%s" % [State.keys()[doing], text(global_position), text(velocity), health,
			named(target), " attacking" if attacking() else "", " dead" if is_dead else "", "" if visible else " hidden",
			"" if solid else " not solid", " weightless" if weightless else ""]
"""


func sources() -> Dictionary:
	return { "soldier": SOLDIER + STATE, "darkling": DARKLING + STATE, "golem": GOLEM + STATE }


func made(w: PackedStringArray) -> Object:
	return scripts[w[1]].new() if w[0] == "creature" else null


func sets(c: Object, w: PackedStringArray) -> bool:
	match w[0]:
		"at":
			c.global_position = vec(w, 1)
		"facing":
			c.ahead = vec(w, 1)
		"floor":
			c.on_floor = w[1] == "1"
		"sense":
			c.sense[w[1]] = float(w[2])
		"touching":
			c.touching = Array(w.slice(1))
		"random":
			c.chances = Array(w.slice(1)).map(func(x: String) -> float: return float(x))
		"first":
			c.first = w[1]
		"target":
			c.target = c.known(w[1])
		_:
			return false
	return true


func does(c: Object, w: PackedStringArray) -> Variant:
	match w[0]:
		"walk_to":
			c.walk_to(vec(w, 1))
		"talk":
			c.talk()
		"start":
			if w.size() > 1:
				c.start(w[1] == "sky")
			else:
				c.start()
		"tick":
			c.tick(float(w[1]))
		"hit":
			return " -> %d" % int(c.take_damage(float(w[1]), c.known(w[2])))
		_:
			return null
	return ""
