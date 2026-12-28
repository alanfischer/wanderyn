extends RefCounted
## What the story (story.gd) sees and does in Godot: the host its run() calls. The game tells it
## what it sees each think (set_actor, set_point, set_golem, set_voice_waiting), think() runs the
## story, and the game carries out the commands it returns (scripts/story_manager.gd).
##
## native/wanderyn/story.h is the same host for the C++ that extern/lite-godot/tools/gdsub.py makes of
## story.gd: each public function here has its twin there, by the same name, doing the same.
## Keep them to what only the game can know or do; anything the story can work out for itself
## belongs in story.gd, where both builds share it.
##
## Godot's space: metres, y up. Actor 0 is the player, whom the soldiers speak to.

enum Act { FACE, SAY, WALK, LOAD_LEVEL_2, PLAY, SHOW_PORTAL, CREDITS }

var _present := {}  # actor -> there (and alive)
var _pos := {}  # actor -> Vector3
var _speaking := {}  # actor -> speaking
var _at := {}  # point -> Vector3, for the points there
var _voice_waiting := false
var _golem := false
var _golem_roaring := false
var _golem_dead := false
var _sword := false
var _said: Array[Dictionary] = []


# What the game sees.

func set_actor(who: int, present: bool, pos: Vector3, speaking: bool) -> void:
	_present[who] = present
	_pos[who] = pos
	_speaking[who] = speaking


func set_point(point: int, present: bool, pos: Vector3) -> void:
	if present:
		_at[point] = pos
	else:
		_at.erase(point)


func clear_points() -> void:
	_at.clear()


func set_golem(present: bool, roaring: bool, dead: bool) -> void:
	_golem = present
	_golem_roaring = roaring
	_golem_dead = dead


func set_sword(held: bool) -> void:
	_sword = held


func set_voice_waiting(waiting: bool) -> void:
	_voice_waiting = waiting


## One look at what the game has said it sees: runs the story, and returns what should happen,
## each a {what: Act, who, arg, target} (who and target -1 for nobody).
func think() -> Array[Dictionary]:
	_said = []
	run()
	return _said


## The story's own: story.gd's.
func run() -> void:
	pass


# The story's host: what run() can ask and do.

func voice_waiting() -> bool:
	return _voice_waiting


func here(who: int) -> bool:
	return _present.get(who, false)


func talking(who: int) -> bool:
	return _speaking.get(who, false)


func has_point(point: int) -> bool:
	return _at.has(point)


## Both there, and nearer than metres across the ground.
func near_actor(a: int, b: int, metres: float) -> bool:
	return here(a) and here(b) and _within(_pos[a], _pos[b], metres, true)


## There, the point there too, and nearer to it than metres: across the ground only when flat.
func at_point(who: int, point: int, metres: float, flat: bool) -> bool:
	return here(who) and has_point(point) and _within(_pos[who], _at[point], metres, flat)


## The player holds a sword.
func has_sword() -> bool:
	return _sword


func golem() -> bool:
	return _golem


func golem_roaring() -> bool:
	return _golem_roaring


func golem_dead() -> bool:
	return _golem_dead


## who turns to target.
func face(who: int, target: int) -> void:
	if here(who):
		_say(Act.FACE, who, 0, target)


## who speaks line to the player; the game ducks the music till it's done.
func say(who: int, line: int) -> void:
	if here(who):
		_say(Act.SAY, who, line, 0)


func walk(who: int, point: int) -> void:
	if here(who) and has_point(point):
		_say(Act.WALK, who, point)


func play(music: int) -> void:
	_say(Act.PLAY, -1, music)


func load_level_2() -> void:
	_say(Act.LOAD_LEVEL_2)


func show_portal() -> void:
	_say(Act.SHOW_PORTAL)


func credits() -> void:
	_say(Act.CREDITS)


func _say(what: Act, who: int = -1, arg: int = 0, target: int = -1) -> void:
	_said.append({what = what, who = who, arg = arg, target = target})


static func _within(a: Vector3, b: Vector3, metres: float, flat: bool) -> bool:
	var d := a - b
	if flat:
		d.y = 0.0
	return d.length_squared() < metres * metres
