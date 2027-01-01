extends SceneTree
## Plays the start of the island as someone in a headset would, with a head and hands of its own making, and says what
## did not go as it should: godot --headless --fixed-fps 60 --path . -s res://tools/test_vr.gd
## With a window and `-- --shots=DIR` it also saves what the eyes see, as PNGs.

const EYE := 1.65

var head := XRPositionalTracker.new()
var hands := {}  # &"left_hand", &"right_hand" -> XRControllerTracker
var player: CharacterBody3D
var fails := 0
var shots := ""


func _initialize() -> void:
	for arg in OS.get_cmdline_user_args():
		if arg.begins_with("--shots="):
			shots = arg.trim_prefix("--shots=")
	head.type = XRServer.TRACKER_HEAD
	head.name = &"head"
	XRServer.add_tracker(head)
	for hand: StringName in [&"left_hand", &"right_hand"]:
		var tracker := XRControllerTracker.new()
		tracker.type = XRServer.TRACKER_CONTROLLER
		tracker.name = hand
		XRServer.add_tracker(tracker)
		hands[hand] = tracker
	_play()


func check(ok: bool, what: String) -> void:
	print("%s: %s" % ["ok" if ok else "FAIL", what])
	if not ok:
		fails += 1


func frames(count: int) -> void:
	for i in count:
		await physics_frame
		await process_frame


func look(at: Vector3, yaw: float, pitch := 0.0) -> void:
	head.set_pose(&"default", Transform3D(Basis.from_euler(Vector3(pitch, yaw, 0.0)), at), Vector3.ZERO, Vector3.ZERO,
		XRPose.XR_TRACKING_CONFIDENCE_HIGH)


## The right hand there in the room, with what it holds along `along`.
func reach(at: Vector3, along: Vector3) -> void:
	var up := Vector3.UP if absf(along.normalized().y) < 0.95 else Vector3.BACK
	var pose := Transform3D(Basis.looking_at(along, up), at)
	for name: StringName in [&"grip", &"aim"]:
		hands[&"right_hand"].set_pose(name, pose, Vector3.ZERO, Vector3.ZERO, XRPose.XR_TRACKING_CONFIDENCE_HIGH)


func pull_trigger() -> void:
	hands[&"right_hand"].set_input(&"trigger", 1.0)
	await frames(8)
	hands[&"right_hand"].set_input(&"trigger", 0.0)
	await frames(4)


func shot(name: String) -> void:
	if shots.is_empty() or DisplayServer.get_name() == "headless":
		return
	await RenderingServer.frame_post_draw
	root.get_texture().get_image().save_png(shots.path_join(name + ".png"))


func _play() -> void:
	await physics_frame  # the first: before the story's title goes up
	var vr := root.get_node(^"VR")
	var story := root.get_node(^"StoryManager")
	vr.start()
	look(Vector3(0.4, EYE, 0.3), 2.0)  # stood off the middle of the room, turned well round
	reach(Vector3(0.6, 1.1, 0.0), Vector3.FORWARD)
	change_scene_to_file("res://scenes/levels/island.tscn")
	await frames(90)
	player = get_first_node_in_group(&"player")
	var rig: Node3D = player.rig
	check(rig != null and root.get_camera_3d() == rig.camera, "the eyes are the headset's")
	check(vr.screen._panel.visible and vr.screen._curtain.visible, "the title is on the panel, on black (%s, %s)" % [
		vr.screen._panel.visible, vr.screen._curtain.visible])
	await shot("title")
	for push: float in [1.0, -1.0]:
		hands[&"left_hand"].set_input(&"primary", Vector2(push, 0.0))
		await frames(4)
		check(story.title_choice.classic == (push > 0.0), "the left stick chooses %s" % ("the classic version" if push > 0.0 else "Play"))
	hands[&"left_hand"].set_input(&"primary", Vector2.ZERO)
	var start: float = player.rotation.y
	await pull_trigger()
	await frames(80)
	OS.delay_msec(700)  # the controls stay up so long by the clock, however fast the frames go
	await shot("controls")
	await pull_trigger()
	await frames(150)
	check(story.game_started and player.is_physics_processing(), "the trigger goes on into the game")
	check(not vr.screen._panel.visible and not vr.screen._curtain.visible, "the title is gone")
	var ahead: Vector3 = -rig.camera.global_basis.z
	check(absf(angle_difference(atan2(-ahead.x, -ahead.z), start)) < 0.05, "it begins looking the way the level says")
	check(absf(rig.camera.global_position.y - player.global_position.y - EYE) < 0.02, "the eyes are as high as the head")
	var level: Node = player.get_parent()
	var tile: MeshInstance3D = level.get_node("Terrain").find_children("*", "MeshInstance3D", true, false)[0]
	var drawn := {tile.get_surface_override_material(0): true}
	for cover in level.get_node("GroundCover").find_children("*", "MultiMeshInstance3D", true, false):
		if cover.material_override is ShaderMaterial:
			drawn[cover.material_override] = true
	var quick := 0
	for m: ShaderMaterial in drawn:
		if "#define GROUND_QUICK" in m.shader.code and m.shader.get_shader_uniform_list().size() > 0:
			quick += 1
	check(quick == 5, "ground, stones, grass and heather draw the headset's way")
	var sun: DirectionalLight3D = level.get_node("Sky").sun_light
	check(sun.shadow_enabled and sun.directional_shadow_mode == DirectionalLight3D.SHADOW_ORTHOGONAL
		and not sun.directional_shadow_blend_splits, "the sun and moon cast shadows from one map")
	await shot("start")

	await _walks(rig)
	await _leans(rig)
	await _looked_at(rig, story)
	await _swings(rig)
	await _shoots(rig)
	await _killed_talking(story)
	print("%d failed" % fails)
	quit(1 if fails else 0)


func _walks(rig: Node3D) -> void:
	var from := player.global_position
	var eyes: Vector3 = rig.camera.global_position
	for i in 30:
		look(Vector3(0.4 + 0.02 * i, EYE, 0.3), 2.0)
		await frames(1)
	await frames(5)
	var went := player.global_position - from
	went.y = 0.0
	var seen: Vector3 = rig.camera.global_position - eyes
	seen.y = 0.0
	check(absf(went.length() - 0.58) < 0.05, "a step in the room is a step in the game (%.2f m of 0.58)" % went.length())
	check(absf(seen.length() - 0.58) < 0.03, "and the eyes go just as far (%.2f m)" % seen.length())

	from = player.global_position
	hands[&"left_hand"].set_input(&"primary", Vector2(0.0, 1.0))
	await frames(40)
	hands[&"left_hand"].set_input(&"primary", Vector2.ZERO)
	await frames(20)
	went = player.global_position - from
	var ahead: Vector3 = -rig.camera.global_basis.z
	check(went.length() > 1.0 and went.normalized().dot(ahead) > 0.9, "the left stick walks the way they look (%.1f m)" % went.length())

	var yaw: float = rig.yaw()
	eyes = rig.camera.global_position
	hands[&"right_hand"].set_input(&"primary", Vector2(1.0, 0.0))
	await frames(30)
	hands[&"right_hand"].set_input(&"primary", Vector2.ZERO)
	await frames(5)
	check(absf(angle_difference(yaw, rig.yaw()) + PI / 4.0) < 0.02, "the right stick turns them once, to the right")
	check(eyes.distance_to(rig.camera.global_position) < 0.05, "about their own head")


## Walked into a wall, with a head that is never quite still, they neither climb it nor stay stuck to it.
func _leans(rig: Node3D) -> void:
	var back := player.global_transform
	var climbed := 0.0
	var least := INF
	# Before walls of the village, each with the way to face it.
	for spot: Array in [[Vector3(46.93979, 0.600221, -4.791728), 2.03836], [Vector3(70.88153, 0.578387, -1.84384), 0.326256],
			[Vector3(51.16128, 0.595503, -13.35106), -1.946422], [Vector3(46.60546, 0.558633, 2.646916), 2.407672]]:
		look(Vector3(0.0, EYE, 0.0), 0.0)
		player.global_position = spot[0]
		player.velocity = Vector3.ZERO
		await frames(2)
		rig.face(spot[1])
		await frames(12)
		hands[&"left_hand"].set_input(&"primary", Vector2(0.0, 1.0))
		var was := 0.0
		for i in 110:
			look(Vector3(0.03 * sin(i * 0.035), EYE, 0.03 * sin(i * 0.022)), 0.0)
			await frames(1)
			if i == 50:
				was = player.global_position.y
		climbed = maxf(climbed, player.global_position.y - was)
		var there := player.global_position
		hands[&"left_hand"].set_input(&"primary", Vector2(0.0, -1.0))
		await frames(12)
		hands[&"left_hand"].set_input(&"primary", Vector2.ZERO)
		least = minf(least, player.global_position.distance_to(there))
	check(climbed < 0.06, "walked into a wall, they don't creep up it (%.2f m)" % climbed)
	check(least > 0.1, "and walk away from it (%.2f m)" % least)
	player.global_transform = back
	player.velocity = Vector3.ZERO
	look(Vector3(0.4, EYE, 0.3), 2.0)
	await frames(3)
	rig.face(back.basis.get_euler().y)
	await frames(10)


## A darkling that only stands there, this far ahead of the player.
func _stand_in(away: float) -> Node3D:
	var who: Node3D = load("res://scenes/entities/darkling.tscn").instantiate()
	var ahead: Vector3 = -player.rig.camera.global_basis.z
	ahead.y = 0.0
	who.position = player.global_position + ahead.normalized() * away
	current_scene.add_child(who)
	who.set_physics_process(false)
	who.health = 100.0
	return who


## The right hand sweeps the weapon down through what is ahead, or as slowly as says.
func _chop(rig: Node3D, over: int) -> void:
	var room: Basis = rig.camera.basis
	var hand: Vector3 = rig.camera.position + room * Vector3(0.1, -0.35, -0.35)
	for i in over + 1:
		var down := lerpf(1.3, -0.5, float(i) / over)
		reach(hand, room * Vector3(0.0, sin(down), -cos(down)))
		await frames(1)
	await frames(6)


## A soldier who minds the player looks them in the eye, wherever their head is: standing, ducked and leant aside.
func _looked_at(rig: Node3D, story: Node) -> void:
	var jeff: Node3D = story.soldiers["Jeff"]
	var was := jeff.global_transform
	var minded: Node3D = jeff.target
	var room: Vector3 = rig.camera.position
	jeff.set_physics_process(false)
	jeff.target = player
	var ahead: Vector3 = -player.global_basis.z
	jeff.global_position = player.global_position + ahead * 1.5
	jeff.rotation = Vector3(0.0, atan2(-ahead.x, -ahead.z), 0.0)
	for way: Array in [["standing", Vector3.ZERO], ["ducked", Vector3(0.0, -0.75, 0.0)], ["on their toes", Vector3(0.0, 0.2, 0.0)],
			["a step aside", Vector3(0.4, -0.2, 0.0)]]:
		look(room + way[1], 2.0)
		await frames(40)
		var off := 0.0
		for eye: int in [jeff.left_eye_bone_idx, jeff.right_eye_bone_idx]:
			var at: Transform3D = jeff.skeleton.global_transform * jeff.skeleton.get_bone_global_pose(eye)
			off = maxf(off, rad_to_deg(at.basis.y.angle_to(rig.camera.global_position - at.origin)))
		check(off < 5.0, "a soldier looks them in the eye, %s (%.1f degrees off)" % [way[0], off])
		await shot("looked_at_" + way[0].replace(" ", "_"))
	look(room, 2.0)
	await frames(20)
	jeff.global_transform = was
	jeff.target = minded
	jeff.set_physics_process(true)


func _swings(rig: Node3D) -> void:
	for kind: String in ["oar", "sword"]:
		var weapon: Node3D = load("res://scenes/entities/%s.tscn" % kind).instantiate()
		current_scene.add_child(weapon)
		player.pickup_item(weapon, true)
		await _chop(rig, 200)
		check(rig.fist.is_ancestor_of(weapon), "the %s is in the right hand" % kind)
		var out: Vector3 = weapon.global_basis.z.normalized()
		check(out.dot(-rig.fist.global_basis.z) > 0.99, "and goes where the hand points it")
		await shot(kind)

		var near := _stand_in(1.0)
		var far := _stand_in(4.0)
		await frames(2)
		await _chop(rig, 200)
		check(near.health == 100.0, "laid on somebody slowly, the %s does nothing" % kind)
		await _chop(rig, 14)
		check(near.health == 100.0 - weapon.damage, "swung, it hurts them, once (%s)" % near.health)
		check(far.health == 100.0, "and nobody out of its reach")
		near.hurt_wait = 0.0
		await _chop(rig, 14)
		check(near.health == 100.0 - 2.0 * weapon.damage, "and again, swung again (%s)" % near.health)
		near.free()
		far.free()


func _shoots(rig: Node3D) -> void:
	var sword: Node3D = player.held_item
	var bow: Node3D = load("res://scenes/entities/crossbow.tscn").instantiate()
	current_scene.add_child(bow)
	player.pickup_item(bow, true)
	check(sword.get_parent() == current_scene and not sword.freeze, "what was held is thrown down")
	await frames(3)
	check(sword.get_node_or_null(^"VRSwing") == null, "and swings no more")
	var aim: Vector3 = rig.camera.basis * Vector3(0.6, 0.5, -0.6)
	reach(rig.camera.position + rig.camera.basis * Vector3(0.15, -0.3, -0.35), aim)
	await frames(3)
	await shot("crossbow")
	hands[&"right_hand"].set_input(&"trigger", 1.0)
	await frames(3)
	var bolt: Node3D = null
	for node in root.get_children():
		if node is RigidBody3D:
			bolt = node
	check(bolt != null and bolt.linear_velocity.normalized().dot((rig.global_basis * aim).normalized()) > 0.99,
		"the crossbow shoots where the hand points")


## A soldier killed in the middle of his line does not leave the story waiting for the end of it.
func _killed_talking(story: Node) -> void:
	var jeff: Node3D = story.soldiers["Jeff"]
	story._start_talking(jeff, 1)
	await frames(3)
	check(story.waiting_for_voice and jeff.is_speaking(), "the story waits while Jeff speaks")
	jeff.die()
	check(not story.waiting_for_voice and not jeff.is_speaking(), "and not once he is dead")
