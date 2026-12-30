extends "trace.gd"
## Plays weapon and bolt scenarios (native/tests/things/*.scenario) through the game's shared scripts as Godot runs them
## (scripts/weapon.gd, bolt.gd), over a thing that senses what each scenario says and writes down what the script has it
## do (shared_project/addons/lite/thing.gd): the same trace thing_trace.cpp writes for their C++. ./run.sh compares them.
##
##   godot --headless --path project --script thing_trace.gd -- out_dir scenario.scenario...
##
## The project is shared_project with the shared scripts in its scripts/. What a scenario's lines say is in
## thing_trace.cpp and trace.h.

const WEAPON := """extends "res://scripts/weapon.gd"
func offer(who: Node3D) -> void: note("offer " + named(who))
func taken() -> void: note("taken")
func thrown(velocity: Vector3) -> void: note("thrown " + text(velocity))
func swing() -> void: note("swing")
func rest() -> void: note("rest")
func thud() -> void: note("thud")
func shoot(from: Vector3, aim: Vector3) -> void: note("shoot %s along %s" % [text(from), text(aim)])
func state() -> String: return "%s%s%s" % ["held by " + named(holder) if held else "lying", " near" if near else "", " in use" if use_left > 0.0 else ""]
"""
const BOLT := """extends "res://scripts/bolt.gd"
func launch(from: Vector3, velocity: Vector3) -> void: note("launch %s at %s" % [text(from), text(velocity)])
func vanish() -> void: note("vanish")
func burst_open() -> void: note("burst")
func state() -> String: return "flying" if in_flight else "spent"
"""


func sources() -> Dictionary:
	return { "weapon": WEAPON, "bolt": BOLT }


func made(w: PackedStringArray) -> Object:
	if not w[0] in scripts:
		return null
	var t: Object = scripts[w[0]].new()
	if w[0] == "weapon":
		t.make = t.Make[w[1]]
		t.start()
	return t


func sets(t: Object, w: PackedStringArray) -> bool:
	if w[0] == "at":
		t.at = vec(w, 1)
	return w[0] == "at"


func does(t: Object, w: PackedStringArray) -> Variant:
	match w[0]:
		"tick":
			t.tick(float(w[1]))
		"take":
			t.take(t.known(w[1]))
		"let_go":
			t.let_go(vec(w, 1))
		"use":
			t.use(Vector3(1.0, 2.0, 3.0), Vector3(0.0, 0.0, -1.0))
		"fire":
			t.fire(vec(w, 1), vec(w, 4), t.known(w[7]))
		"met":
			t.met(t.known(w[1]))
		_:
			return null
	return ""
