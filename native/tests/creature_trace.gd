extends SceneTree
## Plays creature scenarios (native/tests/creatures/*.scenario) through the game's shared creature scripts as
## Godot runs them (scripts/soldier.gd, darkling.gd, golem.gd, on creature.gd), over an actor that senses what each
## scenario says and writes down what the script has it do (creature_project/addons/lite/actor.gd): the same
## trace creature_trace.cpp writes for their C++. ./run.sh compares them.
##
##   godot --headless --path project --script creature_trace.gd -- out_dir scenario.scenario...
##
## The project is creature_project with the shared scripts in its scripts/. What a scenario's lines say is in
## creature_trace.cpp.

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
func prey() -> int: return people.size()
func prey_at(i: int) -> Node3D:
	var p: Dictionary = people.values()[i]
	return p.node if p.alive and p.kind <= Kind.SOLDIER else null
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
const SOURCES := { "soldier": SOLDIER, "darkling": DARKLING, "golem": GOLEM }

var scripts := {}


func _init() -> void:
	var args := OS.get_cmdline_user_args()
	if args.size() < 2:
		printerr("usage: creature_trace.gd -- out_dir scenario.scenario...")
		quit(2)
		return
	for kind: String in SOURCES:
		var script := GDScript.new()
		script.source_code = SOURCES[kind]
		if script.reload() != OK:
			printerr("creature_trace.gd: can't load the ", kind)
			quit(2)
			return
		scripts[kind] = script
	for i in range(1, args.size()):
		var trace: Variant = _play(args[i])
		if trace == null:
			quit(2)
			return
		var out := FileAccess.open(args[0].path_join(args[i].get_file().get_basename() + ".trace"), FileAccess.WRITE)
		out.store_string(trace)
	quit(0)


func _play(path: String) -> Variant:
	var c: Object = null
	var trace := ""
	for line in FileAccess.get_file_as_string(path).split("\n"):
		var w := line.strip_edges().split(" ", false)
		if w.is_empty() or w[0].begins_with("#"):
			continue
		if c == null and w[0] != "creature":
			printerr("creature_trace.gd: no creature yet: ", line)
			return null
		var said := ""
		match w[0]:
			"creature":
				c = scripts[w[1]].new()
				continue
			"someone":
				var node: Node3D = c.known(w[1])
				c.people[w[1]] = { node = node if node else Node3D.new(), kind = c.Kind[w[2]], at = _vec(w, 3), alive = true, attacking = false }
				continue
			"alive", "attacking":
				c.people[w[1]][w[0]] = w[2] == "1"
				continue
			"at":
				c.global_position = _vec(w, 1)
				continue
			"facing":
				c.ahead = _vec(w, 1)
				continue
			"floor":
				c.on_floor = w[1] == "1"
				continue
			"sense":
				c.sense[w[1]] = float(w[2])
				continue
			"touching":
				c.touching = Array(w.slice(1))
				continue
			"random":
				c.chances = Array(w.slice(1)).map(func(x: String) -> float: return float(x))
				continue
			"first":
				c.first = w[1]
				continue
			"target":
				c.target = c.known(w[1])
				continue
			"walk_to":
				c.walk_to(_vec(w, 1))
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
				said = " -> %d" % int(c.take_damage(float(w[1]), c.known(w[2])))
			_:
				printerr("creature_trace.gd: can't read: ", line)
				return null
		trace += "%s%s:%s | %s at %s v %s health %.3f target %s%s%s%s%s%s\n" % [w[0], said, c.did if c.did else " -",
				c.State.keys()[c.doing], c.text(c.global_position), c.text(c.velocity), c.health, c.named(c.target),
				" attacking" if c.attacking() else "", " dead" if c.is_dead else "", "" if c.visible else " hidden",
				"" if c.solid else " not solid", " weightless" if c.weightless else ""]
		c.did = ""
	for p: Dictionary in c.people.values():
		p.node.free()
	return trace


func _vec(w: PackedStringArray, i: int) -> Vector3:
	return Vector3(float(w[i]), float(w[i + 1]), float(w[i + 2]))
