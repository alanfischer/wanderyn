class_name Mouth
extends SkeletonModifier3D
## A soldier's mouth, which makes the shapes of the words he is saying as he says them. tools/mouths.py
## worked them out from the recordings: for each line, how far his jaw has dropped and how his lips are
## drawn, FPS times a second. His animations' own jaw (they flap one, whatever is said) gives way to it.

const LINES := preload("res://assets/voices/mouths.json")
const JAW := "Bip01 Ponytail11"  # the original's name for it
## The jaw's turn from its rest, degrees: his lips together, and his mouth wide open.
const SHUT := -4.0
const OPEN := 17.0
## Lips pursed (W, OO): the lower one goes forward this far, in the model's units, and is this much narrower.
const PURSE := 0.45
const NARROW := 0.14
## A sound's place in its recording is known no better than this, seconds: his mouth keeps its own time,
## and goes by the recording's when they are further apart.
const STRAY := 0.08

var soldier: SoldierLook
var _jaw := -1
var _head := -1
var _fps := 60.0
var _drop: Array = []
var _draw: Array = []
var _time := 0.0


func _ready() -> void:
	_jaw = get_skeleton().find_bone(JAW)
	_head = get_skeleton().find_bone("Bip01 Head")
	_fps = LINES.data["fps"]


## Starts on a line as its recording starts, by the recording's name.
func say(line: String) -> void:
	var shapes: Dictionary = LINES.data["lines"].get(line, {})
	_drop = shapes.get("jaw", [])
	_draw = shapes.get("lips", [])
	_time = -AudioServer.get_output_latency()


func _process_modification_with_delta(delta: float) -> void:
	if _jaw < 0 or _head < 0 or soldier.is_dead:
		return  # his jaw falls as he does
	var drop := 0.0
	var draw := 0.0
	if soldier.is_speaking() and not _drop.is_empty():
		_time += delta
		# In the browser a recording may not say where it is: 0 then.
		var played := soldier.voice_player.get_playback_position()
		if played > 0.0:
			var heard := played + AudioServer.get_time_since_last_mix() - AudioServer.get_output_latency()
			if absf(heard - _time) > STRAY:
				_time = heard
		drop = _at(_drop)
		draw = _at(_draw)
	var skeleton := get_skeleton()
	var rest := skeleton.get_bone_rest(_jaw)
	var pose := skeleton.get_bone_global_pose(skeleton.get_bone_parent(_jaw)) * rest
	pose.basis = pose.basis * Basis(Vector3.RIGHT, deg_to_rad(lerpf(SHUT, OPEN, drop)))
	var purse := maxf(-draw, 0.0)
	var head := skeleton.get_bone_global_pose(_head).basis.orthonormalized()
	pose.origin += head.y * PURSE * purse  # his face's way
	pose.basis = pose.basis * Basis.from_scale(Vector3(1.0 - NARROW * purse, 1.0, 1.0))
	skeleton.set_bone_global_pose(_jaw, pose)


func _at(shapes: Array) -> float:
	var i := clampf(_time * _fps, 0.0, shapes.size() - 1.0)
	return lerpf(shapes[int(i)], shapes[mini(int(i) + 1, shapes.size() - 1)], fposmod(i, 1.0)) / 100.0
