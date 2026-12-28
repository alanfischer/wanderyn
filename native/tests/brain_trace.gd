extends SceneTree
## Plays brain scenarios (native/tests/brains/*.scenario) through the game objects' brains as
## Godot runs them (scripts/darkling/darkling_brain.gd, scripts/golem/golem_brain.gd,
## scripts/brains/*_brain.gd), on a body that
## answers what each scenario says it senses and writes down what the brain has it do: the same
## trace native/tests/brain_trace.cpp writes for their C++. ./run.sh compares them.
##
##   godot --headless --script brain_trace.gd -- project_dir out_dir scenario.scenario...
##
## Each scenario's trace goes to out_dir, by the scenario's name, .trace for .scenario.

const BRAINS := {
	"darkling": "scripts/darkling/darkling_brain.gd",
	"golem": "scripts/golem/golem_brain.gd",
	"pickup": "scripts/brains/pickup_brain.gd",
	"weapon": "scripts/brains/weapon_brain.gd",
	"health": "scripts/brains/health_brain.gd",
	"crossbow": "scripts/brains/crossbow_brain.gd",
}


## Every brain's body at once: what it senses, as the scenario sets it, and what it did.
class FakeBody:
	var sense := { "ground": 1.0, "alive": 1.0, "takes": 1.0 }
	var did := ""
	var anim_names: Array = []
	func _note(what: String) -> void: did += " " + what + ";"
	func _get_sense(k: String) -> float: return sense.get(k, 0.0)
	func _on(k: String) -> bool: return sense.get(k, 0.0) != 0.0
	# The darkling's.
	func has_target() -> bool: return _on("target")
	func distance_to_target() -> float: return _get_sense("distance")
	func target_distance_from_spawn() -> float: return _get_sense("from_spawn")
	func sees_target() -> bool: return _on("sees")
	func on_ground() -> bool: return _on("ground")
	func rolled_into_something() -> bool:
		_note("rolled_into_something")
		return _on("rolled")
	func height_above_spawn() -> float: return _get_sense("height")
	func animation_over() -> bool: return _on("over")
	func animation_time() -> float: return _get_sense("time")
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
	# The golem's (and the darkling's above).
	func play_once(anim: int) -> void: _note("play_once " + anim_names[anim])
	func roar() -> void: _note("roar")
	func throw_rock() -> void: _note("throw_rock")
	# The pickup's.
	func toucher_alive() -> bool: return _on("alive")
	func give() -> bool:
		_note("give")
		return _on("takes")
	func respawn_time() -> float: return _get_sense("respawn")
	func disappear() -> void: _note("disappear")
	func reappear() -> void: _note("reappear")
	# The weapon's (and strike, above).
	func swing() -> void: _note("swing")
	# The crossbow's: who there is, each [where, there, struck].
	var who: Array = []
	func _text(v: Vector3) -> String: return "%.3f %.3f %.3f" % [v.x, v.y, v.z]
	func launch(from: Vector3, velocity: Vector3) -> void: _note("launch %s at %s" % [_text(from), _text(velocity)])
	func targets() -> int: return who.size()
	func target_here(i: int) -> bool: return who[i][1]
	func target_at(i: int) -> Vector3: return who[i][0]
	func struck(i: int) -> bool: return who[i][2]
	func hurt(i: int, damage: float) -> void: _note("hurt %d %.3f" % [i, damage])
	func vanish() -> void: _note("vanish")
	func explode(at: Vector3) -> void: _note("explode " + _text(at))
	# The health's.
	func hit() -> void: _note("hit")
	func die() -> void: _note("die")


var scripts := {}


func _init() -> void:
	var args := OS.get_cmdline_user_args()
	if args.size() < 3:
		printerr("usage: brain_trace.gd -- project_dir out_dir scenario.scenario...")
		quit(2)
		return
	for kind in BRAINS:
		scripts[kind] = load(args[0].path_join(BRAINS[kind]))
		if scripts[kind] == null:
			printerr("brain_trace.gd: can't load ", BRAINS[kind])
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
	var body := FakeBody.new()
	body.anim_names = scripts.darkling.Anim.keys()
	var mind = scripts.darkling.new()
	var boss = scripts.golem.new()
	var grab = scripts.pickup.new()
	var blow = scripts.weapon.new()
	var life = scripts.health.new()
	var shot = scripts.crossbow.new()
	for brain in [mind, boss, grab, blow, life, shot]:
		brain.body = body
	var kind := ""
	var trace := ""
	for line in FileAccess.get_file_as_string(path).split("\n"):
		var w := line.strip_edges().split(" ", false)
		if w.is_empty() or w[0].begins_with("#"):
			continue
		var c := w[0]
		if c == "brain":
			kind = w[1]
			body.anim_names = (scripts.golem if kind == "golem" else scripts.darkling).Anim.keys()
			continue
		if c == "sense":
			if w[1] == "health":
				life.health = float(w[2])
			else:
				body.sense[w[1]] = float(w[2])
			continue
		if c == "nobody":
			body.who.clear()
			continue
		if c == "target":
			body.who.append([_vec(w, 1), w[4] == "1", w[5] == "1"])
			continue
		if kind == "darkling":
			match c:
				"start":
					mind.start(w[1] == "sky")
				"think":
					body.did = ""
					mind.think(float(w[1]))
					trace += scripts.darkling.State.keys()[mind.state] + ":" + (body.did if body.did else " -") + "\n"
				"attacking":
					trace += "attacking %d\n" % (1 if mind.attacking() else 0)
				_:
					printerr("brain_trace.gd: can't read: ", line)
					return null
			continue
		if kind == "golem":
			match c:
				"think":
					body.did = ""
					boss.think(float(w[1]))
					trace += scripts.golem.State.keys()[boss.state] + ":" + (body.did if body.did else " -") + "\n"
				"attacking":
					trace += "attacking %d\n" % (1 if boss.attacking() else 0)
				"can_be_hurt":
					trace += "can_be_hurt %d\n" % (1 if boss.can_be_hurt() else 0)
				"fall":
					boss.fall()
					trace += "fall: " + scripts.golem.State.keys()[boss.state] + "\n"
				_:
					printerr("brain_trace.gd: can't read: ", line)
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
				elif kind == "crossbow":
					shot.think(float(w[1]))
			"fire":
				shot.fire(_vec(w, 1), _vec(w, 4))
			"met":
				shot.met(_vec(w, 1))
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
				printerr("brain_trace.gd: can't read: ", line)
				return null
		var state := ""
		if kind == "pickup":
			state = "available %d retake %.3f respawn %.3f" % [int(grab.available), grab.retake_wait, grab.respawn_wait]
		elif kind == "weapon":
			state = "busy %d" % int(blow.busy)
		elif kind == "crossbow":
			state = "flying %d age %.3f" % [int(shot.flying), shot.age]
		else:
			state = "health %.3f dead %d cooldown %.3f" % [life.health, int(life.dead), life.cooldown]
		trace += "%s%s:%s | %s\n" % [c, said, body.did if body.did else " -", state]
	return trace


func _vec(w: PackedStringArray, i: int) -> Vector3:
	return Vector3(float(w[i]), float(w[i + 1]), float(w[i + 2]))
