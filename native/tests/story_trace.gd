extends SceneTree
## Plays story scenarios (native/tests/story/*.scenario) through the GDScript story, scripts/story/
## story.gd on its host story_host.gd, as Godot runs it, and writes what it said at each think:
## the same trace native/tests/story_trace.cpp prints for the C++ that gdsub.py makes of it.
## ./run.sh compares them.
##
##   godot --headless --script story_trace.gd -- story.gd out_dir scenario.scenario...
##
## Each scenario's trace goes to out_dir, by the scenario's name, .trace for .scenario.

var Story: GDScript


func _init() -> void:
	var args := OS.get_cmdline_user_args()
	if args.size() < 3:
		printerr("usage: story_trace.gd -- story.gd out_dir scenario.scenario...")
		quit(2)
		return
	Story = load(args[0])
	if Story == null:
		printerr("story_trace.gd: can't load ", args[0])
		quit(2)
		return
	for i in range(2, args.size()):
		var trace: Variant = _play(args[i])
		if trace == null:
			quit(2)
			return
		var out := FileAccess.open(args[1].path_join(args[i].get_file().get_basename() + ".trace"), FileAccess.WRITE)
		out.store_string(trace)
	quit(0)


func _play(path: String) -> Variant:
	var tale = Story.new()
	var text := FileAccess.get_file_as_string(path)
	var trace := ""
	var golem := [false, false, false]
	for line in text.split("\n"):
		var w := line.strip_edges().split(" ", false)
		if w.is_empty() or w[0].begins_with("#"):
			continue
		match w[0]:
			"think":
				var said: Array[Dictionary] = tale.think()
				trace += Story.Step.keys()[tale.step] + ":"
				for c in said:
					trace += " " + _command(c) + ";"
				trace += "\n" if said else " -\n"
			"step":
				tale.step = Story.Step[w[1]]
			"here":
				var a: int = Story.Actor[w[1]]
				tale.set_actor(a, true, Vector3(float(w[2]), float(w[3]), float(w[4])), tale.talking(a))
			"gone":
				var a: int = Story.Actor[w[1]]
				tale.set_actor(a, false, tale._pos.get(a, Vector3.ZERO), tale.talking(a))
			"speaking", "silent":
				var a: int = Story.Actor[w[1]]
				tale.set_actor(a, tale.here(a), tale._pos.get(a, Vector3.ZERO), w[0] == "speaking")
			"point":
				tale.set_point(Story.Point[w[1]], true, Vector3(float(w[2]), float(w[3]), float(w[4])))
			"nopoint":
				tale.set_point(Story.Point[w[1]], false, Vector3.ZERO)
			"golem":
				tale.set_golem(w[1] == "1", w[2] == "1", w[3] == "1")
			"voice":
				tale.set_voice_waiting(w[1] == "1")
			"sword":
				tale.set_sword(w[1] == "1")
			_:
				printerr("story_trace.gd: can't read: ", line)
				return null
	return trace


func _actor(a: int) -> String:
	return "NOBODY" if a < 0 else Story.Actor.keys()[a]


func _command(c: Dictionary) -> String:
	match c.what:
		Story.Act.FACE:
			return "face %s %s" % [_actor(c.who), _actor(c.target)]
		Story.Act.SAY:
			return "say %s %d %s" % [_actor(c.who), c.arg, _actor(c.target)]
		Story.Act.WALK:
			return "walk %s %s" % [_actor(c.who), Story.Point.keys()[c.arg]]
		Story.Act.PLAY:
			return "play %s" % Story.Music.keys()[c.arg]
		Story.Act.LOAD_LEVEL_2:
			return "load_level_2"
		Story.Act.SHOW_PORTAL:
			return "show_portal"
		Story.Act.CREDITS:
			return "credits"
	return "?"
