extends CanvasLayer
## On-screen controls for a touch screen: a stick under the left thumb that moves, a drag anywhere
## else that looks, and buttons to jump, use what you hold, run, and change the weather.
##
## The stick and the buttons press the same input actions the keys do (with the stick's tilt as
## the actions' strength, so pmove walks as far as it leans), and the drag turns the player as the
## mouse does. They show from the start on a phone or tablet, and anywhere else after the first
## touch.

## Radians the view turns per pixel dragged.
@export var look_sensitivity := 0.005

## Whether the controls are showing.
var active := false

enum Role { STICK, LOOK, JUMP, ATTACK, RUN, WEATHER }

const BUTTONS := {
	# role: [label, centre in from the right and up from the bottom, radius], in screen heights.
	# The weather button sits up in the top-right corner, and shows only where there is weather.
	Role.ATTACK: ["Attack", Vector2(0.17, 0.2), 0.1],
	Role.JUMP: ["Jump", Vector2(0.4, 0.12), 0.075],
	Role.RUN: ["Run", Vector2(0.14, 0.44), 0.065],
	Role.WEATHER: ["Weather", Vector2(0.09, 0.92), 0.05],
}
## The stick takes touches on this share of the screen from the left.
const STICK_SHARE := 0.4
const STICK_RADIUS := 0.13
## A button is easier to hit than it looks.
const HIT_SLOP := 1.3

var _pad: Control
## Touch index -> Role.
var _touches := {}
## Touch index -> where it was last. A drag's own `relative` will not do in the browser: Godot's web
## build measures it from the last touch in the same place in the browser's list of the touches that
## moved, not from the same finger, so with the stick held a look leapt by the distance between them.
var _last := {}
var _stick_base := Vector2.ZERO
var _stick_at := Vector2.ZERO
var _held := {}
var _running := false


func _ready() -> void:
	layer = 50  # under the title and credits (100)
	process_mode = Node.PROCESS_MODE_ALWAYS
	_pad = Control.new()
	_pad.set_anchors_preset(Control.PRESET_FULL_RECT)
	_pad.mouse_filter = Control.MOUSE_FILTER_IGNORE
	_pad.draw.connect(_draw_pad)
	_pad.resized.connect(_pad.queue_redraw)
	add_child(_pad)
	if VR.active:
		set_process_input(false)
		_set_active(false)
		return
	_set_active(OS.has_feature("mobile") or OS.has_feature("web_android") or OS.has_feature("web_ios"))


func _set_active(on: bool) -> void:
	active = on
	visible = on
	if not on:
		_release_all()


func _notification(what: int) -> void:
	if what == NOTIFICATION_APPLICATION_FOCUS_OUT:
		_release_all()


func _input(event: InputEvent) -> void:
	if event is InputEventScreenTouch:
		if not active:
			_set_active(true)
		if event.pressed and not event.canceled:
			_touch_down(event.index, event.position)
		else:
			_touch_up(event.index)
		_pad.queue_redraw()
	elif event is InputEventScreenDrag and _touches.has(event.index):
		var moved: Vector2 = event.position - _last.get(event.index, event.position)
		_last[event.index] = event.position
		match _touches[event.index]:
			Role.STICK:
				_stick_at = event.position
				_update_stick()
			Role.LOOK:
				var p = _player()
				if p:
					p.look(moved * look_sensitivity)
		_pad.queue_redraw()


func _touch_down(index: int, at: Vector2) -> void:
	var role := _role_at(at)
	_touches[index] = role
	_last[index] = at
	match role:
		Role.STICK:
			_stick_base = at
			_stick_at = at
			_update_stick()
		Role.JUMP:
			Input.action_press(&"jump")
		Role.ATTACK:
			Input.action_press(&"attack")
			var p = _player()
			if p:
				p.use_item()
		Role.RUN:
			_running = not _running
			if _running:
				Input.action_press(&"sprint")
			else:
				Input.action_release(&"sprint")
		Role.WEATHER:
			var key := InputEventKey.new()
			key.keycode = KEY_F5
			key.pressed = true
			Input.parse_input_event(key)
	_held[role] = true


func _touch_up(index: int) -> void:
	if not _touches.has(index):
		return
	var role: Role = _touches[index]
	_touches.erase(index)
	_last.erase(index)
	_held.erase(role)
	match role:
		Role.STICK:
			_stick_at = _stick_base
			_update_stick()
		Role.JUMP:
			Input.action_release(&"jump")
		Role.ATTACK:
			Input.action_release(&"attack")


func _release_all() -> void:
	for index in _touches.keys():
		_touch_up(index)
	_running = false
	Input.action_release(&"sprint")
	if _pad:
		_pad.queue_redraw()


## Presses the move actions as far as the stick leans.
func _update_stick() -> void:
	var lean := (_stick_at - _stick_base) / _px(STICK_RADIUS)
	lean = lean.limit_length(1.0)
	_press(&"move_right", lean.x)
	_press(&"move_left", -lean.x)
	_press(&"move_backward", lean.y)
	_press(&"move_forward", -lean.y)


func _press(action: StringName, strength: float) -> void:
	if strength > 0.05:
		Input.action_press(action, strength)
	else:
		Input.action_release(action)


func _role_at(at: Vector2) -> Role:
	for role in _buttons():
		if at.distance_to(_button_centre(BUTTONS[role])) < _px(BUTTONS[role][2]) * HIT_SLOP:
			return role
	if at.x < _size().x * STICK_SHARE:
		return Role.STICK
	return Role.LOOK


func _player() -> Node:
	var p := get_tree().get_first_node_in_group(&"player")
	# The story turns the player's input off while it shows the title or holds the player still.
	if p and p.is_processing_input():
		return p
	return null


## The buttons showing: the weather's only on a level with weather (the island's).
func _buttons() -> Array:
	var scene := get_tree().current_scene
	if scene and scene.get_node_or_null(^"Weather"):
		return BUTTONS.keys()
	return BUTTONS.keys().filter(func(role): return role != Role.WEATHER)


func _size() -> Vector2:
	return _pad.size


## Screen heights to pixels.
func _px(heights: float) -> float:
	return heights * _size().y


func _button_centre(button: Array) -> Vector2:
	return _size() - Vector2(_px(button[1].x), _px(button[1].y))


func _draw_pad() -> void:
	var font := ThemeDB.fallback_font
	var font_size := int(_px(0.032))
	# The stick: where the thumb went down, or a hint of it at rest.
	var r := _px(STICK_RADIUS)
	var base := _stick_base if _held.has(Role.STICK) else Vector2(_px(0.24), _size().y - _px(0.24))
	var knob := _stick_at if _held.has(Role.STICK) else base
	knob = base + (knob - base).limit_length(r)
	_pad.draw_circle(base, r, Color(1, 1, 1, 0.08))
	_pad.draw_arc(base, r, 0, TAU, 48, Color(1, 1, 1, 0.35), 2.0, true)
	_pad.draw_circle(knob, r * 0.42, Color(1, 1, 1, 0.35 if _held.has(Role.STICK) else 0.2))

	for role in _buttons():
		var b: Array = BUTTONS[role]
		var c := _button_centre(b)
		var lit: bool = _held.has(role) or (role == Role.RUN and _running)
		_pad.draw_circle(c, _px(b[2]), Color(1, 1, 1, 0.3 if lit else 0.1))
		_pad.draw_arc(c, _px(b[2]), 0, TAU, 48, Color(1, 1, 1, 0.45), 2.0, true)
		var text: String = b[0]
		var fs := font_size if role != Role.WEATHER else int(font_size * 0.8)
		var w := font.get_string_size(text, HORIZONTAL_ALIGNMENT_LEFT, -1, fs).x
		_pad.draw_string(font, c + Vector2(-w * 0.5, fs * 0.35), text, HORIZONTAL_ALIGNMENT_LEFT, -1, fs,
				Color(1, 1, 1, 0.85))
