extends SceneTree
## Plays scenarios of the small shared brains (native/tests/brains/*.scenario: scripts/brains/'s
## pickup, weapon and health) through their GDScript, as Godot runs them, on a body that answers
## as each scenario says and writes down what the brain has it do: the same trace
## native/tests/brains_trace.cpp prints for their C++. ./run.sh compares them.
##
##   godot --headless --script brains_trace.gd -- brains_dir out_dir scenario.scenario...

## Every brain's body at once.
class FakeBody:
	var alive := true
	var takes := true
	var respawn := 0.0
	var did := ""
	func _note(what: String) -> void: did += " " + what + ";"
	func toucher_alive() -> bool: return alive
	func give() -> bool:
		_note("give")
		return takes
	func respawn_time() -> float: return respawn
	func disappear() -> void: _note("disappear")
	func reappear() -> void: _note("reappear")
	func swing() -> void: _note("swing")
	func strike() -> void: _note("strike")
	func hit() -> void: _note("hit")
	func die() -> void: _note("die")


func _init() -> void:
	var args := OS.get_cmdline_user_args()
	if args.size() < 3:
		printerr("usage: brains_trace.gd -- brains_dir out_dir scenario.scenario...")
		quit(2)
		return
	for i in range(2, args.size()):
		var trace: Variant = _play(args[0], args[i])
		if trace == null:
			quit(2)
			return
		var out := FileAccess.open(args[1].path_join(args[i].get_file().get_basename() + ".trace"), FileAccess.WRITE)
		out.store_string(trace)
	quit(0)


func _play(dir: String, path: String) -> Variant:
	var body := FakeBody.new()
	var grab = load(dir.path_join("pickup_brain.gd")).new()
	var blow = load(dir.path_join("weapon_brain.gd")).new()
	var life = load(dir.path_join("health_brain.gd")).new()
	grab.body = body
	blow.body = body
	life.body = body
	var kind := ""
	var trace := ""
	for line in FileAccess.get_file_as_string(path).split("\n"):
		var w := line.strip_edges().split(" ", false)
		if w.is_empty() or w[0].begins_with("#"):
			continue
		var c := w[0]
		if c == "brain":
			kind = w[1]
			continue
		if c == "sense":
			match w[1]:
				"alive": body.alive = w[2] == "1"
				"takes": body.takes = w[2] == "1"
				"respawn": body.respawn = float(w[2])
				"health": life.health = float(w[2])
				_:
					printerr("brains_trace.gd: no sense ", w[1])
					return null
			continue
		body.did = ""
		var said := ""
		match c:
			"think":
				if kind == "pickup":
					grab.think(float(w[1]))
				elif kind == "health":
					life.think(float(w[1]))
			"touched":
				said = " -> 1" if grab.touched() else " -> 0"
			"taken":
				grab.taken()
			"dropped":
				grab.dropped()
			"use":
				blow.use()
			"finished":
				blow.finished()
			"hurt":
				said = " -> 1" if life.hurt(float(w[1])) else " -> 0"
			_:
				printerr("brains_trace.gd: can't read: ", line)
				return null
		var state := ""
		if kind == "pickup":
			state = "available %d retake %.3f respawn %.3f" % [int(grab.available), grab.retake_wait, grab.respawn_wait]
		elif kind == "weapon":
			state = "busy %d" % int(blow.busy)
		else:
			state = "health %.3f dead %d cooldown %.3f" % [life.health, int(life.dead), life.cooldown]
		trace += "%s%s:%s | %s\n" % [c, said, body.did if body.did else " -", state]
	return trace
