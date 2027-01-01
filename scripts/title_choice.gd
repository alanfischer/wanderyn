extends HBoxContainer
## Under the title, the version to play: as it is now, or the classic one (Classic). Left and right, or the stick in a
## headset, go from one to the other, and so does the mouse, or a finger, on it; what goes on from the title
## (story_manager.gd) goes on with the one that is lit.

const WORDS: Array[String] = ["Play", "Classic version"]
const LIT := Color.WHITE
const UNLIT := Color(1.0, 1.0, 1.0, 0.35)
const PUSHED := 0.5  # how far a headset's stick goes over to change it

var classic := false
var _words: Array[Label] = []
var _open := true


func _ready() -> void:
	set_anchors_and_offsets_preset(Control.PRESET_FULL_RECT)
	anchor_top = 0.76
	anchor_bottom = 0.86
	offset_top = 0.0
	offset_bottom = 0.0
	alignment = BoxContainer.ALIGNMENT_CENTER
	mouse_filter = Control.MOUSE_FILTER_IGNORE
	add_theme_constant_override("separation", 90)
	# As the controls' picture has it, where there is that font.
	var font := SystemFont.new()
	font.font_names = PackedStringArray(["Georgia", "Gelasio", "Times New Roman", "Noto Serif", "serif"])
	font.font_italic = true
	for word in WORDS:
		var label := Label.new()
		label.text = word
		label.add_theme_font_override("font", font)
		label.add_theme_font_size_override("font_size", 40)
		label.mouse_filter = Control.MOUSE_FILTER_IGNORE
		label.size_flags_vertical = Control.SIZE_SHRINK_CENTER
		add_child(label)
		_words.append(label)
	_light()
	if not VR.active:
		Input.mouse_mode = Input.MOUSE_MODE_VISIBLE


## It is settled: the mouse goes back to looking about.
func close() -> void:
	_open = false
	if not VR.active:
		Input.mouse_mode = Input.MOUSE_MODE_CAPTURED


func _input(event: InputEvent) -> void:
	if not _open:
		return
	if event.is_action_pressed(&"move_left") or event.is_action_pressed(&"ui_left"):
		_choose(false)
	elif event.is_action_pressed(&"move_right") or event.is_action_pressed(&"ui_right"):
		_choose(true)
	elif event is InputEventMouse or event is InputEventScreenTouch:
		var at: Vector2 = make_input_local(event).position
		for i in _words.size():
			if _words[i].get_rect().grow(20.0).has_point(at):
				_choose(i == 1)


func _process(_delta: float) -> void:
	if not _open or not VR.active:
		return
	var player := get_tree().get_first_node_in_group(&"player")
	if player and player.rig:
		var push: float = player.rig.walk().x
		if absf(push) > PUSHED:
			_choose(push > 0.0)


func _choose(the_classic: bool) -> void:
	classic = the_classic
	_light()


func _light() -> void:
	for i in _words.size():
		_words[i].modulate = LIT if (i == 1) == classic else UNLIT
