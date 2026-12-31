class_name Blink
extends Node
## A soldier's blinking: every few seconds, and now and then twice over, his lids shut and open again, by the
## "blink" shape tools/model_art.py gives his model.

const SHAPE := &"blink"
## Seconds between one blink and the next, at least and at most, and how often another follows it straight away.
const LEAST := 2.0
const MOST := 6.5
const AGAIN := 0.15
const AGAIN_WAIT := 0.12
## Seconds his lids take to shut, stay shut, and take to open.
const SHUTTING := 0.07
const SHUT := 0.04
const OPENING := 0.14

var mesh: MeshInstance3D
var _shape := -1
var _time := 0.0  # since this blink began: less than 0, until it does


## Has a creature blink, if his model can.
static func on(creature: Node3D) -> Blink:
	for its: MeshInstance3D in creature.find_children("*", "MeshInstance3D", true, false):
		if its.find_blend_shape_by_name(SHAPE) >= 0:
			var blink := Blink.new()
			blink.mesh = its
			creature.add_child(blink)
			return blink
	return null


func _ready() -> void:
	_shape = mesh.find_blend_shape_by_name(SHAPE)
	_time = -randf_range(0.0, MOST)


func _process(delta: float) -> void:
	_time += delta
	if _time < 0.0:
		return
	if _time >= SHUTTING + SHUT + OPENING:
		_time = -AGAIN_WAIT if randf() < AGAIN else -randf_range(LEAST, MOST)
	mesh.set_blend_shape_value(_shape, shut_at(_time))


## How far his lids are shut, that long into a blink: 0 to 1.
static func shut_at(time: float) -> float:
	if time < SHUTTING:
		return smoothstep(0.0, SHUTTING, time)
	return 1.0 - smoothstep(SHUTTING + SHUT, SHUTTING + SHUT + OPENING, time)


## No more of it: his eyes stay open.
func stop() -> void:
	set_process(false)
	mesh.set_blend_shape_value(_shape, 0.0)
