extends SceneTree
## Plays darkling scenarios (native/tests/darkling/*.scenario) through the GDScript darkling brain,
## scripts/darkling/darkling_brain.gd, as Godot runs it, on a body that answers what the scenario
## says it sees and writes down what the brain has it do: the same trace
## native/tests/darkling_trace.cpp prints for the C++ that gdsub.py makes of it. ./run.sh
## compares them.
##
##   godot --headless --script darkling_trace.gd -- darkling_brain.gd out_dir scenario.scenario...
##
## Each scenario's trace goes to out_dir, by the scenario's name, .trace for .scenario.

var Brain: GDScript


## What the brain sees, as the scenario sets it; what it does, written down.
class FakeBody:
	var target := false
	var sees := false
	var ground := true
	var rolled := false
	var over := false
	var distance := 0.0
	var from_spawn := 0.0
	var height := 0.0
	var time := 0.0
	var did := ""

	func _note(what: String) -> void:
		did += " " + what + ";"

	func has_target() -> bool: return target
	func distance_to_target() -> float: return distance
	func target_distance_from_spawn() -> float: return from_spawn
	func sees_target() -> bool: return sees
	func on_ground() -> bool: return ground
	func rolled_into_something() -> bool:
		_note("rolled_into_something")
		return rolled
	func height_above_spawn() -> float: return height
	func animation_over() -> bool: return over
	func animation_time() -> float: return time
	func drop_dead_target() -> void: pass
	func target_player() -> void: _note("target_player")
	func choose_target() -> void: _note("choose_target")
	func hide_away() -> void: _note("hide_away")
	func fall_from_sky() -> void: _note("fall_from_sky")
	func roll_toward_target() -> void: _note("roll_toward_target")
	func land() -> void: _note("land")
	func stand_up() -> void: _note("stand_up")
	func stop() -> void: _note("stop")
	func face_target(dt: float) -> void: _note("face_target %.3f" % dt)
	func walk_toward_target() -> void: _note("walk_toward_target")
	func animate(anim: int) -> void: _note("animate " + anim_names[anim])
	func strike() -> void: _note("strike")
	func leap() -> void: _note("leap")
	func hurt_target(reach: float) -> void: _note("hurt_target %.3f" % reach)
	var anim_names: Array = []


func _init() -> void:
	var args := OS.get_cmdline_user_args()
	if args.size() < 3:
		printerr("usage: darkling_trace.gd -- darkling_brain.gd out_dir scenario.scenario...")
		quit(2)
		return
	Brain = load(args[0])
	if Brain == null:
		printerr("darkling_trace.gd: can't load ", args[0])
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
	var brain = Brain.new()
	var body := FakeBody.new()
	body.anim_names = Brain.Anim.keys()
	brain.body = body
	var trace := ""
	for line in FileAccess.get_file_as_string(path).split("\n"):
		var w := line.strip_edges().split(" ", false)
		if w.is_empty() or w[0].begins_with("#"):
			continue
		match w[0]:
			"start":
				brain.start(w[1] == "sky")
			"think":
				body.did = ""
				brain.think(float(w[1]))
				trace += Brain.State.keys()[brain.state] + ":" + (body.did if body.did else " -") + "\n"
			"attacking":
				trace += "attacking %d\n" % (1 if brain.attacking() else 0)
			"sense":
				match w[1]:
					"target", "sees", "ground", "rolled", "over":
						body.set(w[1], w[2] == "1")
					"distance", "from_spawn", "height", "time":
						body.set(w[1], float(w[2]))
					_:
						printerr("darkling_trace.gd: no sense ", w[1])
						return null
			_:
				printerr("darkling_trace.gd: can't read: ", line)
				return null
	return trace
