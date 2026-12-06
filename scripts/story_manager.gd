extends Node
## Story Manager
##
## State machine coordinating narrative flow for soldier NPCs.
## Handles dialogue triggers, voice playback, music ducking, and waypoint navigation.

enum State {
	NONE,
	TITLE_SCREEN,
	CONTROLS_SCREEN,
	BOB_WAIT_FOR_PLAYER_1,
	BOB_TALK_TO_PLAYER_1,
	BOB_WALK_TO_POINT_1,
	BOB_TALK_TO_PLAYER_2,
	BOB_WALK_TO_POINT_2,
	BOB_WALK_TO_POINT_3,
	JEFF_WAIT_FOR_PLAYER_1,
	JEFF_TALK_TO_PLAYER_1,
	FRED_TALK_TO_PLAYER_1,
	JEFF_TALK_TO_PLAYER_2,
	FRED_TALK_TO_PLAYER_2,
	JEFF_TALK_TO_PLAYER_3,
	FRED_TALK_TO_PLAYER_3,
	JEFF_TALK_TO_PLAYER_4,
	JEFF_FRED_WALK_TO_POINT_1,
	JEFF_TALK_TO_PLAYER_5,
	JEFF_WAIT_FOR_WEAPON,
	JEFF_FRED_WALK_TO_POINT_2,
	JEFF_FRED_WALK_TO_POINT_3,
	JEFF_WALK_TO_POINT_4,
	WAIT_FOR_CELLAR,
	LEVEL_2,
	GOLEM_ROAR,
	GOLEM_BATTLE,
	GOLEM_DEAD,
	CREDITS_SCREEN_1,
	CREDITS_SCREEN_2,
	CREDITS_SCREEN_3,
	CREDITS_SCREEN_4,
	CREDITS_SCREEN_5,
	CREDITS_SCREEN_6,
	CREDITS_DONE,
}

const TRIGGER_DISTANCE: float = 4.0  # Distance to trigger dialogue
const CELLAR_TRIGGER_DISTANCE: float = 2.0  # Distance to trigger cathedral entrance
const ARRIVAL_DISTANCE: float = 1.25  # C++ 50 units * 0.025 scale


## Horizontal distance only (ignore Y) for arrival checks
func _xz_distance(a: Node3D, b: Node3D) -> float:
	var diff = a.global_position - b.global_position
	return Vector2(diff.x, diff.z).length()

var current_state: State = State.NONE
var soldiers: Dictionary = {}  # name -> Soldier
var story_points: Dictionary = {}  # "Name_N" -> StoryPoint
var player: Node3D = null
var audio_manager: Node = null
var think_timer: float = 0.0
var waiting_for_voice: bool = false
var current_speaker: Soldier = null
var player_weapon: Node = null  # Actual weapon object, persists across level transitions
var golem: Node = null  # Reference to the golem boss
var portal_sprite: Node = null  # Reference to the portal sprite effect
var title_canvas: CanvasLayer = null  # Title/controls screen overlay
var controls_shown_msec: int = 0
var _press_seen := false  # A press since the last think
var _pressed_since_think := false  # One in the tenth of a second before this think
var title_rect: TextureRect = null  # The image display
var title_fade: ColorRect = null  # Fade overlay
var game_started: bool = false  # True once gameplay begins
var credits_canvas: CanvasLayer = null  # Credits screen overlay
var credits_rect: TextureRect = null  # Credits image display
var credits_fade: ColorRect = null  # Credits fade overlay
var credits_ready: bool = false  # True once credits UI is ready for input


func _ready() -> void:
	current_state = State.TITLE_SCREEN


func _process(delta: float) -> void:
	think_timer += delta
	if think_timer >= 0.1:
		think_timer = 0.0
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


func register_soldier(soldier_name: String, soldier: Soldier) -> void:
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


func _get_soldier(soldier_name: String) -> Soldier:
	var soldier = soldiers.get(soldier_name)
	if soldier and is_instance_valid(soldier) and not soldier.is_dead:
		return soldier as Soldier
	return null


func _get_story_point(character_name: String, number: int) -> StoryPoint:
	var key = "%s_%d" % [character_name, number]
	return story_points.get(key) as StoryPoint


func _get_player_position() -> Vector3:
	var p = _find_player()
	if p:
		return p.global_position
	return Vector3.ZERO


func _distance_to_player(node: Node3D, use_3d: bool = false) -> float:
	var p = _find_player()
	if node == null or p == null:
		return INF
	if use_3d:
		return node.global_position.distance_to(p.global_position)
	return _xz_distance(node, p)


func _start_talking(soldier: Soldier, line_number: int) -> void:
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


func _on_voice_finished(soldier: Soldier) -> void:
	if soldier != current_speaker:
		return

	waiting_for_voice = false
	current_speaker = null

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

	# Allow skipping to cellar from any pre-cellar state
	if current_state < State.WAIT_FOR_CELLAR:
		var load_level_point = story_points.get("LoadLevel2_0") as StoryPoint
		if load_level_point and _distance_to_player(load_level_point, true) < CELLAR_TRIGGER_DISTANCE:
			current_state = State.WAIT_FOR_CELLAR

	var bob = _get_soldier("Bob")
	var jeff = _get_soldier("Jeff")
	var fred = _get_soldier("Fred")

	match current_state:
		State.BOB_WAIT_FOR_PLAYER_1:
			if bob and _distance_to_player(bob) < TRIGGER_DISTANCE:
				bob.target = _find_player()
				_start_talking(bob, 1)
				current_state = State.BOB_TALK_TO_PLAYER_1

		State.BOB_TALK_TO_PLAYER_1:
			if bob and not bob.is_speaking():
				var point = _get_story_point("Bob", 1)
				if point:
					bob.walk_to_story_point(point)
				current_state = State.BOB_WALK_TO_POINT_1

		State.BOB_WALK_TO_POINT_1:
			var point = _get_story_point("Bob", 1)
			if bob and point and _xz_distance(bob, point) < ARRIVAL_DISTANCE:
				bob.target = _find_player()
				_start_talking(bob, 2)
				current_state = State.BOB_TALK_TO_PLAYER_2
			elif not point:
				push_warning("Story: Bob_1 story point not found!")

		State.BOB_TALK_TO_PLAYER_2:
			if bob and not bob.is_speaking():
				var point = _get_story_point("Bob", 2)
				if point:
					bob.walk_to_story_point(point)
				current_state = State.BOB_WALK_TO_POINT_2

		State.BOB_WALK_TO_POINT_2:
			var point = _get_story_point("Bob", 2)
			if bob and point and _xz_distance(bob, point) < ARRIVAL_DISTANCE:
				var point3 = _get_story_point("Bob", 3)
				if point3:
					bob.walk_to_story_point(point3)
				current_state = State.BOB_WALK_TO_POINT_3

		State.BOB_WALK_TO_POINT_3:
			# Bob walks off, transition to Jeff's sequence
			current_state = State.JEFF_WAIT_FOR_PLAYER_1

		State.JEFF_WAIT_FOR_PLAYER_1:
			if jeff and _distance_to_player(jeff) < TRIGGER_DISTANCE:
				jeff.target = _find_player()
				if fred:
					fred.target = jeff
				_start_talking(jeff, 1)
				current_state = State.JEFF_TALK_TO_PLAYER_1

		State.JEFF_TALK_TO_PLAYER_1:
			if jeff and not jeff.is_speaking():
				if jeff:
					jeff.target = fred
				if fred:
					fred.target = _find_player()
				_start_talking(fred, 1)
				current_state = State.FRED_TALK_TO_PLAYER_1

		State.FRED_TALK_TO_PLAYER_1:
			if fred and not fred.is_speaking():
				if jeff:
					jeff.target = _find_player()
				if fred:
					fred.target = jeff
				_start_talking(jeff, 2)
				current_state = State.JEFF_TALK_TO_PLAYER_2

		State.JEFF_TALK_TO_PLAYER_2:
			if jeff and not jeff.is_speaking():
				if jeff:
					jeff.target = fred
				if fred:
					fred.target = _find_player()
				_start_talking(fred, 2)
				current_state = State.FRED_TALK_TO_PLAYER_2

		State.FRED_TALK_TO_PLAYER_2:
			if fred and not fred.is_speaking():
				if jeff:
					jeff.target = _find_player()
				if fred:
					fred.target = jeff
				_start_talking(jeff, 3)
				current_state = State.JEFF_TALK_TO_PLAYER_3

		State.JEFF_TALK_TO_PLAYER_3:
			if jeff and not jeff.is_speaking():
				if jeff:
					jeff.target = fred
				if fred:
					fred.target = _find_player()
				_start_talking(fred, 3)
				current_state = State.FRED_TALK_TO_PLAYER_3

		State.FRED_TALK_TO_PLAYER_3:
			if fred and not fred.is_speaking():
				if jeff:
					jeff.target = _find_player()
				if fred:
					fred.target = jeff
				_start_talking(jeff, 4)
				current_state = State.JEFF_TALK_TO_PLAYER_4

		State.JEFF_TALK_TO_PLAYER_4:
			if jeff and not jeff.is_speaking():
				# Both walk to their first points
				var jeff_point = _get_story_point("Jeff", 1)
				var fred_point = _get_story_point("Fred", 1)
				if jeff and jeff_point:
					jeff.walk_to_story_point(jeff_point)
				if fred and fred_point:
					fred.walk_to_story_point(fred_point)
				current_state = State.JEFF_FRED_WALK_TO_POINT_1

		State.JEFF_FRED_WALK_TO_POINT_1:
			var jeff_point = _get_story_point("Jeff", 1)
			var fred_point = _get_story_point("Fred", 1)
			var jeff_arrived = jeff == null or jeff_point == null or _xz_distance(jeff, jeff_point) < ARRIVAL_DISTANCE
			var fred_arrived = fred == null or fred_point == null or _xz_distance(fred, fred_point) < ARRIVAL_DISTANCE
			if jeff_arrived and fred_arrived:
				if jeff:
					jeff.target = _find_player()
				if fred:
					fred.target = _find_player()
				_start_talking(jeff, 5)
				current_state = State.JEFF_TALK_TO_PLAYER_5

		State.JEFF_TALK_TO_PLAYER_5:
			if jeff and not jeff.is_speaking():
				# Wait for player to get a weapon
				current_state = State.JEFF_WAIT_FOR_WEAPON

		State.JEFF_WAIT_FOR_WEAPON:
			# In the original, this checked if player has a sword
			# For now, we'll just wait for player to approach Jeff again
			if jeff and _distance_to_player(jeff) < TRIGGER_DISTANCE * 0.5:
				var jeff_point = _get_story_point("Jeff", 2)
				var fred_point = _get_story_point("Fred", 2)
				if jeff and jeff_point:
					jeff.walk_to_story_point(jeff_point)
				if fred and fred_point:
					fred.walk_to_story_point(fred_point)
				current_state = State.JEFF_FRED_WALK_TO_POINT_2

		State.JEFF_FRED_WALK_TO_POINT_2:
			var jeff_point = _get_story_point("Jeff", 2)
			var fred_point = _get_story_point("Fred", 2)
			var jeff_arrived = jeff == null or jeff_point == null or _xz_distance(jeff, jeff_point) < ARRIVAL_DISTANCE
			var fred_arrived = fred == null or fred_point == null or _xz_distance(fred, fred_point) < ARRIVAL_DISTANCE
			if jeff_arrived and fred_arrived:
				var jeff_point3 = _get_story_point("Jeff", 3)
				var fred_point3 = _get_story_point("Fred", 3)
				if jeff and jeff_point3:
					jeff.walk_to_story_point(jeff_point3)
				if fred and fred_point3:
					fred.walk_to_story_point(fred_point3)
				current_state = State.JEFF_FRED_WALK_TO_POINT_3

		State.JEFF_FRED_WALK_TO_POINT_3:
			var jeff_point = _get_story_point("Jeff", 3)
			var fred_point = _get_story_point("Fred", 3)
			var jeff_arrived = jeff == null or jeff_point == null or _xz_distance(jeff, jeff_point) < ARRIVAL_DISTANCE
			var fred_arrived = fred == null or fred_point == null or _xz_distance(fred, fred_point) < ARRIVAL_DISTANCE
			if jeff_arrived and fred_arrived:
				var jeff_point4 = _get_story_point("Jeff", 4)
				if jeff and jeff_point4:
					jeff.walk_to_story_point(jeff_point4)
				current_state = State.JEFF_WALK_TO_POINT_4

		State.JEFF_WALK_TO_POINT_4:
			# Wait for Jeff to reach point 4, then wait for cellar
			var jeff_point4 = _get_story_point("Jeff", 4)
			if jeff == null or jeff_point4 == null or _xz_distance(jeff, jeff_point4) < ARRIVAL_DISTANCE:
				current_state = State.WAIT_FOR_CELLAR

		State.WAIT_FOR_CELLAR:
			# Check for level 2 transition point (cellar)
			var load_level_point = story_points.get("LoadLevel2_0") as StoryPoint
			if load_level_point and _distance_to_player(load_level_point, true) < CELLAR_TRIGGER_DISTANCE:
				_load_level_2()
				current_state = State.LEVEL_2

		State.LEVEL_2:
			# Wait for golem to start roaring (player got close)
			_level_2_behavior()

		State.GOLEM_ROAR:
			# Wait for roar to finish, then start battle music
			_golem_roar_behavior()

		State.GOLEM_BATTLE:
			_golem_battle_behavior()

		State.GOLEM_DEAD:
			_golem_dead_behavior()


func _load_level_2() -> void:
	# Change background music for cathedral
	var am = _find_audio_manager()
	if am and am.has_method("play_music"):
		am.play_music("res://assets/music/glynRBrownGordianTombAdventuresSoftMono.ogg")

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


func _level_2_behavior() -> void:
	if golem == null or not is_instance_valid(golem):
		return

	if golem.current_state == Golem.State.ROAR:
		var am = _find_audio_manager()
		if am:
			am.stop_music()
		current_state = State.GOLEM_ROAR


func _golem_roar_behavior() -> void:
	if golem == null or not is_instance_valid(golem):
		return

	if golem.current_state != Golem.State.ROAR:
		var am = _find_audio_manager()
		if am:
			am.play_music("res://assets/music/taximCooperationDemoSoftMono.ogg")
		current_state = State.GOLEM_BATTLE


func _golem_battle_behavior() -> void:
	if golem == null or not is_instance_valid(golem):
		return

	if golem.is_dead:
		# Golem died! Change music and show portal
		var am = _find_audio_manager()
		if am:
			am.play_music("res://assets/music/fallenSoftMono.ogg")

		if portal_sprite and is_instance_valid(portal_sprite):
			portal_sprite.visible = true

		current_state = State.GOLEM_DEAD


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
	get_tree().root.add_child(title_canvas)

	# Black background
	title_fade = ColorRect.new()
	title_fade.color = Color(0, 0, 0, 1)
	title_fade.set_anchors_preset(Control.PRESET_FULL_RECT)
	title_canvas.add_child(title_fade)

	# Title image
	title_rect = TextureRect.new()
	title_rect.set_anchors_preset(Control.PRESET_FULL_RECT)
	title_rect.stretch_mode = TextureRect.STRETCH_KEEP_ASPECT_CENTERED
	title_rect.modulate.a = 0.0
	title_canvas.add_child(title_rect)

	var tex = load("res://assets/textures/wanderynTitle.bmp") as Texture2D
	if tex:
		title_rect.texture = tex

	# Fade in
	var tween = get_tree().create_tween()
	tween.tween_property(title_rect, "modulate:a", 1.0, 1.0)


func _transition_to_controls() -> void:
	current_state = State.CONTROLS_SCREEN
	controls_shown_msec = Time.get_ticks_msec()

	# The controls picture shows the keys; on a touch screen the controls are told in words.
	var touch: bool = TouchControls.active
	var tex = null if touch else load("res://assets/textures/wanderynControls.bmp") as Texture2D
	if tex == null and not touch:
		_start_game()
		return

	# Fade out title, fade in controls
	var tween = get_tree().create_tween()
	tween.tween_property(title_rect, "modulate:a", 0.0, 0.5)
	tween.tween_callback(func():
		title_rect.texture = tex
		if touch:
			title_rect.add_child(_touch_controls_label())
	)
	tween.tween_property(title_rect, "modulate:a", 1.0, 0.5)


func _touch_controls_label() -> Label:
	var label := Label.new()
	label.set_anchors_preset(Control.PRESET_FULL_RECT)
	label.horizontal_alignment = HORIZONTAL_ALIGNMENT_CENTER
	label.vertical_alignment = VERTICAL_ALIGNMENT_CENTER
	label.add_theme_font_size_override("font_size", 40)
	label.add_theme_constant_override("line_spacing", 12)
	label.text = "Controls\n\nLeft thumb - Move\nDrag - Look\nButtons - Jump, Attack, Run\n\nTap to begin"
	return label


func _start_game() -> void:
	current_state = State.BOB_WAIT_FOR_PLAYER_1
	game_started = true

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

	for creature in get_tree().get_nodes_in_group("creatures"):
		creature.set_process(false)
		creature.set_physics_process(false)


func _resume_gameplay() -> void:
	var p = _find_player()
	if p:
		p.set_process(true)
		p.set_physics_process(true)
		p.set_process_input(true)

	for creature in get_tree().get_nodes_in_group("creatures"):
		creature.set_process(true)
		creature.set_physics_process(true)


func _golem_dead_behavior() -> void:
	if portal_sprite == null or not is_instance_valid(portal_sprite):
		return

	if _distance_to_player(portal_sprite) < 4.0:
		_fade_to_credits()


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
	get_tree().root.add_child(credits_canvas)

	# Black background - starts transparent for fade in
	credits_fade = ColorRect.new()
	credits_fade.color = Color(0, 0, 0, 0)
	credits_fade.set_anchors_preset(Control.PRESET_FULL_RECT)
	credits_canvas.add_child(credits_fade)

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


func _credits_screen_behavior(_screen_num: int, texture_path: String, next_state: State) -> void:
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


func _transition_to_next_credits(next_state: State) -> void:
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


func reset() -> void:
	current_state = State.BOB_WAIT_FOR_PLAYER_1
	waiting_for_voice = false
	current_speaker = null
	think_timer = 0.0
