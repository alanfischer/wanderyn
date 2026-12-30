extends SceneTree
## What creature_trace.gd and thing_trace.gd share, as trace.h for the C++: reading a scenario, and writing what its
## script did, over the stand-ins in shared_project/addons/lite/.
##
## A program that extends this gives sources(), what each kind it plays is on top of the game's script, and the
## functions under it.

var scripts := {}


## Each kind's own script: its name -> its source.
func sources() -> Dictionary:
	return {}


## The one a scenario's first line asks for, null for none.
func made(_w: PackedStringArray) -> Object:
	return null


## A line that only changes what it senses; false for one that isn't.
func sets(_c: Object, _w: PackedStringArray) -> bool:
	return false


## A line that has the script act: what its trace says after the line's first word, or null for one that isn't.
func does(_c: Object, _w: PackedStringArray) -> Variant:
	return null


func _init() -> void:
	var args := OS.get_cmdline_user_args()
	if args.size() < 2:
		printerr("usage: -- out_dir scenario.scenario...")
		quit(2)
		return
	var from := sources()
	for kind: String in from:
		var script := GDScript.new()
		script.source_code = from[kind]
		if script.reload() != OK:
			printerr("can't load the ", kind)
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
		if c == null:
			c = made(w)
			if c == null:
				printerr(path, ": nothing to play: ", line)
				return null
			continue
		if c.tell_of(w) or sets(c, w):
			continue
		var said: Variant = does(c, w)
		if said == null:
			printerr(path, ": can't read: ", line)
			return null
		trace += "%s%s:%s | %s\n" % [w[0], said, c.did if c.did else " -", c.state()]
		c.did = ""
	for p: Dictionary in c.people.values():
		p.node.free()
	return trace


static func vec(w: PackedStringArray, i: int) -> Vector3:
	return Vector3(float(w[i]), float(w[i + 1]), float(w[i + 2]))
