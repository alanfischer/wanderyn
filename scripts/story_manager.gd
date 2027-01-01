extends Node
## Story Manager
##
## Carries out the story for soldier NPCs: dialogue, voice playback and its captions, music ducking, waypoint
## navigation, and the title, controls and credits screens. The story's steps themselves, and
## what moves it from one to the next, are scripts/story/story.gd, which the calculator build
## runs too, as the C++ extern/lite-godot/tools/gdsub.py makes of it: each think this reports what it sees
## and does what the story says.

const Story := preload("res://scripts/story/story.gd")
## What the soldiers' lines and the golem's roar say: the captions.
const Lines := preload("res://scripts/story/lines.gd")
const TitleChoice := preload("res://scripts/title_choice.gd")
## The story's steps.
const State := Story.Step
## The soldiers by the story's actor numbers (Story.Actor.BOB is 1).
const SOLDIER_NAMES: Array[String] = ["", "Bob", "Jeff", "Fred"]
const MUSIC: Dictionary = {
	Story.Music.MUSIC_CATHEDRAL: "res://assets/music/glynRBrownGordianTombAdventures.ogg",
	Story.Music.MUSIC_BATTLE: "res://assets/music/taximCooperationDemo.ogg",
	Story.Music.MUSIC_FALLEN: "res://assets/music/fallen.ogg",
}

var story := Story.new()
## The story's step. The story moves it on in play; the screens below move it themselves.
var current_state: Story.Step:
	get:
		return story.step
	set(value):
		story.step = value
var point_nodes: Dictionary = {}  # the story's point id -> StoryPoint, this think
var soldiers: Dictionary = {}  # name -> SoldierLook
var story_points: Dictionary = {}  # "Name_N" -> StoryPoint
var player: Node3D = null
var audio_manager: Node = null
var think_timer: float = 0.0
var waiting_for_voice: bool = false
var current_speaker: SoldierLook = null
var player_weapon: Node = null  # Actual weapon object, persists across level transitions
var golem: Node = null  # Reference to the golem boss
var portal_sprite: Node = null  # Reference to the portal sprite effect
var title_canvas: CanvasLayer = null  # Title/controls screen overlay
var controls_shown_msec: int = 0
var _press_seen := false  # A press since the last think
var _pressed_since_think := false  # One in the tenth of a second before this think
var title_rect: TextureRect = null  # The image display
var title_fade: ColorRect = null  # Fade overlay
var title_choice: TitleChoice = null  # Which version to play, under the title, where there is a choice
var game_started: bool = false  # True once gameplay begins
var credits_canvas: CanvasLayer = null  # Credits screen overlay
var credits_rect: TextureRect = null  # Credits image display
var credits_fade: ColorRect = null  # Credits fade overlay
var credits_ready: bool = false  # True once credits UI is ready for input
var caption_canvas: CanvasLayer = null  # The caption at the foot of the screen, made when first shown
var caption_label: Label = null
var caption_until_msec: int = 0  # When a timed caption goes; 0 while it waits to be cleared


func _ready() -> void:
	current_state = State.TITLE_SCREEN


func _process(_delta: float) -> void:
	if caption_until_msec and Time.get_ticks_msec() >= caption_until_msec:
		clear_caption()


## The story thinks every tenth of a second of the physics' fixed ticks, as the creatures move, so
## it plays the same at any frame rate; the time over a tenth carries on to the next.
func _physics_process(delta: float) -> void:
	think_timer += delta
	if think_timer >= 0.1:
		think_timer -= 0.1
		_pressed_since_think = _press_seen
		_press_seen = false
		_think()


## Notes a press that goes on from a title, controls or credits screen. The story thinks every
## tenth of a second, and a click or a tap is often over between two thinks.
func _input(event: InputEvent) -> void:
	if event.is_action_pressed(&"move_forward") or event.is_action_pressed(&"attack") or event.is_action_pressed(&"use") \
			or (event is InputEventScreenTouch and event.pressed):
		_press_seen = true


func _pressed_to_go_on() -> bool:
	return _pressed_since_think or Input.is_mouse_button_pressed(MOUSE_BUTTON_LEFT)


func register_soldier(soldier_name: String, soldier: SoldierLook) -> void:
	soldiers[soldier_name] = soldier
	soldier.voice_finished.connect(_on_voice_finished.bind(soldier))


func register_story_point(key: String, point: StoryPoint) -> void:
	story_points[key] = point


func _find_player() -> Node3D:
	if player == null:
		player = get_tree().get_first_node_in_group("player")
	return player


func _find_audio_manager() -> Node:
	if audio_manager == null:
		audio_manager = get_tree().get_first_node_in_group("audio_manager")
	return audio_manager


func _get_soldier(soldier_name: String) -> SoldierLook:
	var soldier = soldiers.get(soldier_name)
	if soldier and is_instance_valid(soldier) and not soldier.is_dead:
		return soldier as SoldierLook
	return null


func _get_player_position() -> Vector3:
	var p = _find_player()
	if p:
		return p.global_position
	return Vector3.ZERO


func _start_talking(soldier: SoldierLook, line_number: int) -> void:
	if soldier == null:
		return

	waiting_for_voice = true
	current_speaker = soldier

	# Duck music
	var am = _find_audio_manager()
	if am and am.has_method("duck_music"):
		am.duck_music()

	# Make soldier face player and speak
	soldier.target = _find_player()
	soldier.speak(line_number)
	if soldier.is_speaking():
		show_caption("%s: %s" % [soldier.soldier_name, Lines.text(soldier.soldier_name, line_number)])


func _on_voice_finished(soldier: SoldierLook) -> void:
	if soldier != current_speaker:
		return

	waiting_for_voice = false
	current_speaker = null
	clear_caption()

	# Unduck music
	var am = _find_audio_manager()
	if am and am.has_method("unduck_music"):
		am.unduck_music()


func _think() -> void:
	if waiting_for_voice:
		return

	# Handle title/controls screens
	if current_state == State.TITLE_SCREEN:
		_title_screen_behavior()
		return
	if current_state == State.CONTROLS_SCREEN:
		_controls_screen_behavior()
		return

	# Handle credits screens
	if current_state == State.CREDITS_SCREEN_1:
		_credits_screen_behavior(1, "res://assets/textures/wanderynCredits1.bmp", State.CREDITS_SCREEN_2)
		return
	if current_state == State.CREDITS_SCREEN_2:
		_credits_screen_behavior(2, "res://assets/textures/wanderynCredits2.bmp", State.CREDITS_SCREEN_3)
		return
	if current_state == State.CREDITS_SCREEN_3:
		_credits_screen_behavior(3, "res://assets/textures/wanderynCredits3.bmp", State.CREDITS_SCREEN_4)
		return
	if current_state == State.CREDITS_SCREEN_4:
		_credits_screen_behavior(4, "res://assets/textures/wanderynCredits4.bmp", State.CREDITS_SCREEN_5)
		return
	if current_state == State.CREDITS_SCREEN_5:
		_credits_screen_behavior(5, "res://assets/textures/wanderynCredits6.bmp", State.CREDITS_SCREEN_6)

	if current_state == State.CREDITS_SCREEN_6:
		_credits_screen_behavior(6, "res://assets/textures/wanderynCredits5.bmp", State.CREDITS_DONE)
		return
	if current_state == State.CREDITS_DONE:
		return  # Game over

	_tell_story()
	for command in story.think():
		_carry_out(command)


## What the story sees: the player, the soldiers, the story points, the portal and the golem.
func _tell_story() -> void:
	var p := _find_player()
	story.set_actor(Story.Actor.PLAYER, p != null, p.global_position if p else Vector3.ZERO, false)
	for who in [Story.Actor.BOB, Story.Actor.JEFF, Story.Actor.FRED]:
		var soldier := _get_soldier(SOLDIER_NAMES[who])
		story.set_actor(who, soldier != null, soldier.global_position if soldier else Vector3.ZERO,
				soldier != null and soldier.is_speaking())
	story.clear_points()
	point_nodes.clear()
	for point in story_points.values():
		if is_instance_valid(point):
			var id := _point_of(point.character_name, point.point_number)
			if id >= 0:
				story.set_point(id, true, point.global_position)
				point_nodes[id] = point
	var portal_there: bool = portal_sprite != null and is_instance_valid(portal_sprite)
	story.set_point(Story.Point.PORTAL, portal_there, portal_sprite.global_position if portal_there else Vector3.ZERO)
	var golem_there: bool = golem != null and is_instance_valid(golem)
	story.set_golem(golem_there, golem_there and golem.is_roaring(),
			golem_there and golem.is_dead)
	story.set_sword(p != null and p.held_item != null and p.held_item.make == Weapon.Make.SWORD)
	story.set_voice_waiting(waiting_for_voice)


## A wanderyn_story entity's point, or -1: "Jeff" 2 is JEFF_2, "LoadLevel2" 0 is LOAD_LEVEL_2
## (native/wanderyn/story.h's point_of has the same rule).
static func _point_of(character_name: String, number: int) -> int:
	if character_name == "LoadLevel2":
		return Story.Point.LOAD_LEVEL_2 if number == 0 else -1
	var key := "%s_%d" % [character_name.to_upper(), number]
	return Story.Point.get(key, -1) if key != "PORTAL" and number >= 0 and number <= 9 else -1


func _actor_node(who: int) -> Node3D:
	if who == Story.Actor.PLAYER:
		return _find_player()
	return _get_soldier(SOLDIER_NAMES[who]) if who > 0 and who < SOLDIER_NAMES.size() else null


## One thing the story says should happen.
func _carry_out(command: Dictionary) -> void:
	var what: int = command.what
	var soldier := _actor_node(command.who) as SoldierLook
	if what == Story.Act.FACE:
		if soldier:
			soldier.target = _actor_node(command.target)
	elif what == Story.Act.SAY:
		_start_talking(soldier, command.arg)
	elif what == Story.Act.WALK:
		var point: StoryPoint = point_nodes.get(command.arg)
		if soldier and point:
			soldier.walk_to(point.global_position)
	elif what == Story.Act.LOAD_LEVEL_2:
		_load_level_2()
	elif what == Story.Act.PLAY:
		var am = _find_audio_manager()
		if am == null:
			return
		if command.arg == Story.Music.MUSIC_STOP:
			am.stop_music()
		elif am.has_method("play_music"):
			am.play_music(MUSIC[command.arg])
	elif what == Story.Act.SHOW_PORTAL:
		if portal_sprite and is_instance_valid(portal_sprite):
			portal_sprite.visible = true
	elif what == Story.Act.CREDITS:
		_fade_to_credits()


func _load_level_2() -> void:
	# (The story has already put on the cathedral's music.)
	# Preserve player's weapon by reparenting to StoryManager
	var p = _find_player()
	if p and p.held_item:
		player_weapon = p.held_item
		player_weapon.get_parent().remove_child(player_weapon)
		add_child(player_weapon)
		p.held_item = null

	# Clear references to old scene objects before changing scenes
	soldiers.clear()
	story_points.clear()
	player = null
	audio_manager = null
	current_speaker = null
	waiting_for_voice = false
	clear_caption()
	golem = null
	portal_sprite = null

	# Load the cathedral scene
	get_tree().change_scene_to_file("res://scenes/levels/cathedral.tscn")


func register_golem(g: Node) -> void:
	golem = g


func register_portal_sprite(sprite: Node) -> void:
	portal_sprite = sprite
	if portal_sprite:
		portal_sprite.visible = false


func _title_screen_behavior() -> void:
	# Show title screen on first call
	if title_canvas == null:
		_show_title_screen()
		return

	# Wait for input to proceed to controls
	if _pressed_to_go_on():
		_transition_to_controls()


func _controls_screen_behavior() -> void:
	# Wait for input to start game, past the press that brought the controls up (a tap on a
	# touch screen is often still down at the next think).
	if Time.get_ticks_msec() - controls_shown_msec < 600:
		return
	if _pressed_to_go_on():
		_start_game()


func _show_title_screen() -> void:
	# Pause gameplay
	_pause_gameplay()

	# Create overlay
	title_canvas = CanvasLayer.new()
	title_canvas.layer = 100

	# Black background
	title_fade = ColorRect.new()
	title_fade.color = Color(0, 0, 0, 1)
	title_fade.set_anchors_preset(Control.PRESET_FULL_RECT)
	title_canvas.add_child(title_fade)
	_put_up(title_canvas, title_fade)

	# Title image
	title_rect = TextureRect.new()
	title_rect.set_anchors_preset(Control.PRESET_FULL_RECT)
	title_rect.stretch_mode = TextureRect.STRETCH_KEEP_ASPECT_CENTERED
	title_rect.modulate.a = 0.0
	title_canvas.add_child(title_rect)

	var tex = load("res://assets/textures/wanderynTitle.bmp") as Texture2D
	if tex:
		title_rect.texture = tex

	if Classic.here():
		title_choice = TitleChoice.new()
		title_rect.add_child(title_choice)  # so that it fades with the picture

	# Fade in
	var tween = get_tree().create_tween()
	tween.tween_property(title_rect, "modulate:a", 1.0, 1.0)


## Over the whole screen, on its black ground; in a headset, on the panel there.
func _put_up(canvas: CanvasLayer, ground: ColorRect) -> void:
	if VR.active:
		VR.screen.show_layer(canvas, ground)
	else:
		get_tree().root.add_child(canvas)


func _transition_to_controls() -> void:
	current_state = State.CONTROLS_SCREEN
	controls_shown_msec = Time.get_ticks_msec()
	if title_choice:
		title_choice.close()
		if title_choice.classic:
			Classic.play(get_tree().current_scene)

	# The pictures are in Georgia Italic, 28 pixels high for the title and 22 for the rest.
	var picture := "wanderynControls"
	if VR.active:
		picture = "wanderynControlsVR"
	elif TouchControls.active:
		picture = "wanderynControlsTouch"
	var tex := load("res://assets/textures/%s.bmp" % picture) as Texture2D
	if tex == null:
		_start_game()
		return

	# Fade out title, fade in controls
	var tween = get_tree().create_tween()
	tween.tween_property(title_rect, "modulate:a", 0.0, 0.5)
	tween.tween_callback(func():
		title_rect.texture = tex
		if title_choice:
			title_choice.queue_free()
			title_choice = null
	)
	tween.tween_property(title_rect, "modulate:a", 1.0, 0.5)


func _start_game() -> void:
	current_state = Story.FIRST_STEP
	game_started = true
	# In a headset the player may have put it on, or turned round, since the level began.
	var p := _find_player()
	if p:
		p.face(p.rotation.y)

	# Fade out and remove title screen
	var tween = get_tree().create_tween()
	tween.tween_property(title_rect, "modulate:a", 0.0, 0.5)
	tween.tween_property(title_fade, "color:a", 0.0, 1.0)
	tween.tween_callback(func():
		if title_canvas:
			title_canvas.queue_free()
			title_canvas = null
			title_rect = null
			title_fade = null
		_resume_gameplay()
	)


func _pause_gameplay() -> void:
	var p = _find_player()
	if p:
		p.set_process(false)
		p.set_physics_process(false)
		p.set_process_input(false)

	for creature in get_tree().get_nodes_in_group("actors"):
		creature.set_process(false)
		creature.set_physics_process(false)


func _resume_gameplay() -> void:
	var p = _find_player()
	if p:
		p.set_process(true)
		p.set_physics_process(true)
		p.set_process_input(true)

	for creature in get_tree().get_nodes_in_group("actors"):
		creature.set_process(true)
		creature.set_physics_process(true)


func _fade_to_credits() -> void:
	current_state = State.CREDITS_SCREEN_1
	credits_ready = false

	# Stop gameplay
	_pause_gameplay()

	# Stop all audio except music
	for audio in get_tree().get_nodes_in_group("sfx"):
		audio.stop()

	# Create credits overlay
	credits_canvas = CanvasLayer.new()
	credits_canvas.layer = 100

	# Black background - starts transparent for fade in
	credits_fade = ColorRect.new()
	credits_fade.color = Color(0, 0, 0, 0)
	credits_fade.set_anchors_preset(Control.PRESET_FULL_RECT)
	credits_canvas.add_child(credits_fade)
	_put_up(credits_canvas, credits_fade)

	# Credits image display
	credits_rect = TextureRect.new()
	credits_rect.set_anchors_preset(Control.PRESET_FULL_RECT)
	credits_rect.stretch_mode = TextureRect.STRETCH_KEEP_ASPECT_CENTERED
	credits_rect.modulate.a = 0.0
	credits_canvas.add_child(credits_rect)

	# Fade to black first
	var tween = get_tree().create_tween()
	tween.tween_property(credits_fade, "color:a", 1.0, 1.5)
	tween.tween_callback(func():
		credits_ready = true
	)


func _credits_screen_behavior(_screen_num: int, texture_path: String, next_state: Story.Step) -> void:
	if credits_canvas == null:
		return

	# Show this credits screen on first call
	if credits_rect.texture == null or not texture_path in credits_rect.texture.resource_path:
		_show_credits_screen(texture_path)
		return

	# Wait for input to proceed to next
	if credits_ready and _pressed_to_go_on():
		_transition_to_next_credits(next_state)


func _show_credits_screen(texture_path: String) -> void:
	credits_ready = false

	var tex = load(texture_path) as Texture2D
	if tex == null:
		push_warning("Could not load credits screen: " + texture_path)
		credits_ready = true
		return

	credits_rect.texture = tex

	# Fade in
	var tween = get_tree().create_tween()
	tween.tween_property(credits_rect, "modulate:a", 1.0, 1.0)
	tween.tween_callback(func():
		credits_ready = true
	)


func _transition_to_next_credits(next_state: Story.Step) -> void:
	credits_ready = false

	if next_state == State.CREDITS_DONE:
		# Final fade out
		var tween = get_tree().create_tween()
		tween.tween_property(credits_rect, "modulate:a", 0.0, 1.0)
		tween.tween_callback(func():
			current_state = State.CREDITS_DONE
			get_tree().quit()
		)
	else:
		# Fade out current, then state change will show next
		var tween = get_tree().create_tween()
		tween.tween_property(credits_rect, "modulate:a", 0.0, 0.5)
		tween.tween_callback(func():
			credits_rect.texture = null  # Clear so next screen will load
			current_state = next_state
		)


func stop() -> void:
	current_state = State.NONE
	waiting_for_voice = false
	current_speaker = null
	clear_caption()


func reset() -> void:
	current_state = Story.FIRST_STEP
	waiting_for_voice = false
	current_speaker = null
	clear_caption()
	think_timer = 0.0


## A caption at the foot of the screen, as the native builds show what is said: who and what
## ("Bob: Look out!"), till clear_caption(), or for seconds if more than 0.
func show_caption(text: String, seconds: float = 0.0) -> void:
	if caption_canvas == null:
		caption_canvas = CanvasLayer.new()
		caption_canvas.layer = 50  # over the game and the touch controls, under the title and credits
		if VR.active:
			VR.screen.show_layer(caption_canvas)
		else:
			add_child(caption_canvas)
		caption_label = Label.new()
		caption_label.set_anchors_preset(Control.PRESET_BOTTOM_WIDE)
		caption_label.anchor_left = 0.12
		caption_label.anchor_right = 0.88
		caption_label.offset_top = -24
		caption_label.offset_bottom = -24
		caption_label.grow_vertical = Control.GROW_DIRECTION_BEGIN  # a long line grows up the screen
		caption_label.horizontal_alignment = HORIZONTAL_ALIGNMENT_CENTER
		caption_label.vertical_alignment = VERTICAL_ALIGNMENT_BOTTOM
		caption_label.autowrap_mode = TextServer.AUTOWRAP_WORD_SMART
		caption_label.add_theme_font_size_override("font_size", 26)
		caption_label.add_theme_color_override("font_outline_color", Color.BLACK)
		caption_label.add_theme_constant_override("outline_size", 8)
		caption_label.mouse_filter = Control.MOUSE_FILTER_IGNORE
		caption_canvas.add_child(caption_label)
	caption_label.text = text
	caption_canvas.visible = true
	caption_until_msec = Time.get_ticks_msec() + int(seconds * 1000.0) if seconds > 0.0 else 0


func clear_caption() -> void:
	caption_until_msec = 0
	if caption_canvas:
		caption_canvas.visible = false
