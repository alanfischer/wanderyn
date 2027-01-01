extends SceneTree
## Checks the classic version, chosen on the title screen (scripts/title_choice.gd, scripts/classic.gd), by playing the
## start of the game each way: godot --headless --fixed-fps 60 --path . -s res://tools/test_classic.gd
## On a screen, `-- --shots=folder` saves pictures of it.

const CLASSIC := "res://assets/models/classic/"

var fails := 0
var shots := ""
var classic: GDScript  # by load: -s compiles this before the game's own classes are there


func _initialize() -> void:
	for arg in OS.get_cmdline_user_args():
		if arg.begins_with("--shots="):
			shots = arg.trim_prefix("--shots=")
	# Nothing is drawn but for a picture, which is slow without a graphics card. Needs --fixed-fps.
	RenderingServer.render_loop_enabled = false
	_play()


func check(ok: bool, what: String) -> void:
	print("%s: %s" % ["ok" if ok else "FAIL", what])
	if not ok:
		fails += 1


func frames(count: int) -> void:
	for i in count:
		await physics_frame
		await process_frame


func press(key: Key) -> void:
	for down: bool in [true, false]:
		var event := InputEventKey.new()
		event.physical_keycode = key
		event.keycode = key
		event.pressed = down
		Input.parse_input_event(event)
		await frames(8)


func shot(name: String) -> void:
	if shots.is_empty() or DisplayServer.get_name() == "headless":
		return
	RenderingServer.render_loop_enabled = true
	for i in 3:
		await RenderingServer.frame_post_draw
	root.get_texture().get_image().save_png(shots.path_join(name + ".png"))
	RenderingServer.render_loop_enabled = false


func mesh_of(node: Node, its_name: String) -> MeshInstance3D:
	var found := node.find_children(its_name, "MeshInstance3D", true, false)
	return found[0] if found.size() == 1 else null


## The pictures its surfaces show, by file, whatever the sky has made of their materials.
func pictures(mesh: MeshInstance3D) -> Array[String]:
	var out: Array[String] = []
	for i in mesh.get_surface_override_material_count():
		var mat := OvercastMaterials.source_of(mesh.get_active_material(i)) as BaseMaterial3D
		out.append(mat.albedo_texture.resource_path if mat and mat.albedo_texture else "")
	return out


func wears_classic(node: Node, its_name: String) -> bool:
	var mesh := mesh_of(node, its_name)
	return mesh != null and mesh.skin != null and mesh.get_node_or_null(mesh.skeleton) is Skeleton3D \
		and pictures(mesh).all(func(path: String) -> bool: return path.begins_with(CLASSIC))


func _play() -> void:
	await process_frame
	classic = load("res://scripts/classic.gd")
	await _through_title(false)
	var soldier: Node = root.get_node(^"StoryManager").soldiers["Bob"]
	check(not classic.on and not wears_classic(soldier, "soldier") and soldier.blink != null, "Play keeps the new models")
	for frog: Node in get_nodes_in_group(&"actors"):
		if frog is Frog:
			check(not wears_classic(frog, "frog"), "the new frog too")
			break
	root.get_node(^"StoryManager").stop()
	await _through_title(true)
	await _look_about()
	print("%d failed" % fails)
	quit(1 if fails else 0)


## From the title into the game.
func _through_title(the_classic: bool) -> void:
	var story := root.get_node(^"StoryManager")
	story.current_state = story.State.TITLE_SCREEN
	change_scene_to_file("res://scenes/levels/island.tscn")
	await frames(90)
	check(story.title_choice != null and not story.title_choice.classic, "the title offers a choice, and Play is lit")
	await shot("title")
	if the_classic:
		await press(KEY_D)
		check(story.title_choice.classic, "right goes to the classic version")
		await press(KEY_A)
		check(not story.title_choice.classic, "left goes back")
		await press(KEY_RIGHT)
		check(story.title_choice.classic, "and so does the arrow, to the classic version")
		for i: int in [0, 1]:
			var word: Label = story.title_choice._words[i]
			var point := InputEventMouseMotion.new()
			point.position = root.get_final_transform() * word.get_global_rect().get_center()
			Input.parse_input_event(point)
			await frames(3)
			check(story.title_choice.classic == (i == 1), "the mouse on %s lights it" % word.text)
		var words: Rect2 = story.title_choice._words[0].get_global_rect().merge(story.title_choice._words[1].get_global_rect())
		check(absf(words.get_center().x - root.get_visible_rect().get_center().x) < 2.0, "the choice is in the middle")
		await shot("title_classic")
	check(story.current_state == story.State.TITLE_SCREEN, "choosing does not go on from the title")
	await press(KEY_W)
	await frames(80)
	check(story.current_state == story.State.CONTROLS_SCREEN and story.title_choice == null, "the controls come next")
	OS.delay_msec(700)  # they stay up so long by the clock, however fast the frames go
	await press(KEY_W)
	await frames(150)
	check(story.game_started and story.title_canvas == null, "and then the game")


func _look_about() -> void:
	var story := root.get_node(^"StoryManager")
	check(classic.on, "the classic version is on")
	for who: String in story.soldiers:
		var soldier: Node = story.soldiers[who]
		check(wears_classic(soldier, "soldier"), "%s is the classic soldier %s" % [who,
			pictures(mesh_of(soldier, "soldier")).map(func(path: String) -> String: return path.get_file())])
		check(soldier.blink == null, "%s has no lids to blink" % who)
	check(wears_classic(current_scene, "lifeboat"), "so is the lifeboat")
	var frogs := get_nodes_in_group(&"actors").filter(func(who: Node) -> bool: return who is Frog)
	check(not frogs.is_empty() and frogs.all(wears_classic.bind("frog")), "so are the %d frogs" % frogs.size())
	for frog: Node in frogs:
		if frog.visible:
			await _stand_before(frog, "frog")
			break
	for who: Node in get_nodes_in_group(&"actors"):
		if "spawn_as_meteor" in who:
			check(wears_classic(who, "darkling"), "%s is the classic darkling" % who.name)
	await _stand_before(story.soldiers["Bob"], "bob")
	await _stand_before(story.soldiers["Jeff"], "jeff")
	# What spawns later comes so too: the cathedral's.
	story.stop()
	change_scene_to_file("res://scenes/levels/cathedral.tscn")
	await frames(60)
	check(wears_classic(story.golem, "golem"), "the golem is the classic one")
	await _stand_before(story.golem, "golem")
	for who: Node in get_nodes_in_group(&"actors"):
		if "spawn_as_meteor" in who:
			check(wears_classic(who, "darkling"), "%s is the classic darkling" % who.name)
			await _stand_before(who, "darkling")
			who.take_damage(1000.0, null)
			await frames(120)
			check(who.is_dead, "it dies")
			await _stand_before(who, "darkling_dead")
			break


func _stand_before(who: Node3D, name: String) -> void:
	if shots.is_empty() or DisplayServer.get_name() == "headless":
		return
	var camera := Camera3D.new()
	var lamp := OmniLight3D.new()
	lamp.light_energy = 2.0
	lamp.omni_range = 12.0
	current_scene.add_child(camera)
	camera.add_child(lamp)
	var away := 4.0 if name == "golem" else 1.0 if name == "frog" else 2.0
	camera.global_position = who.global_position + who.global_basis.z * away + Vector3.UP * 1.5
	camera.look_at(who.global_position + Vector3.UP * (1.2 if name == "golem" else 0.1 if name == "frog" else 1.0))
	camera.make_current()
	await frames(3)
	await shot(name)
	camera.queue_free()
