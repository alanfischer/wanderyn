extends SceneTree
## Checks that the dead fall and come to rest on the ground, both those seen and those whose skeletons are not
## updated in time (too far off, or a frame was slow): godot --headless --fixed-fps 60 --path . -s res://tools/test_ragdoll.gd

const REST_WITHIN := 900  # physics frames

var fails := 0


func _initialize() -> void:
	_play()


func check(ok: bool, what: String) -> void:
	print("%s: %s" % ["ok" if ok else "FAIL", what])
	if not ok:
		fails += 1


func _play() -> void:
	await process_frame
	var ground := StaticBody3D.new()
	var shape := CollisionShape3D.new()
	shape.shape = BoxShape3D.new()
	shape.shape.size = Vector3(40.0, 1.0, 40.0)
	shape.position.y = -0.5
	ground.add_child(shape)
	root.add_child(ground)
	for what: String in ["darkling", "soldier"]:
		await _die(what, true)
		await _die(what, false)
	print("%d failed" % fails)
	quit(1 if fails else 0)


func _die(what: String, seen: bool) -> void:
	var name := "a %s %s" % [what, "seen" if seen else "not updated"]
	var who: Node3D = load("res://scenes/entities/%s.tscn" % what).instantiate()
	who.setup({"targetname": "Jeff", "body": "2"})
	root.add_child(who)
	who.set_physics_process(false)  # it only stands there
	who.set_process(false)
	who.animation_player.pause()
	for i in 5:
		await physics_frame
		await process_frame
	var skeleton: Skeleton3D = who.skeleton
	if not seen:
		for child in skeleton.get_children():
			if child is SkeletonModifier3D:
				child.process_mode = Node.PROCESS_MODE_DISABLED
				child.active = false
	await process_frame
	var doll := Ragdoll.fall(who, skeleton, who.PARTS, 1, Vector3.ZERO, Vector3(0.0, 1.5, -2.5))
	if seen:
		skeleton.set_bone_pose_rotation(0, skeleton.get_bone_pose_rotation(0))  # as its animation would
		skeleton.force_update_all_bone_transforms()
		skeleton.advance(0.0)
	var frames := 0
	while doll.is_physics_processing() and frames < REST_WITHIN:
		await physics_frame
		frames += 1
	check(doll._waited > 2 if not seen else doll._waited <= 2, "%s fell after %d frames" % [name, doll._waited])
	check(doll._poses.size() == skeleton.get_bone_count(), "%s has %d poses for %d bones" % [name, doll._poses.size(), skeleton.get_bone_count()])
	check(not doll.is_physics_processing(), "%s came to rest (%d frames)" % [name, frames])
	var head := (skeleton.global_transform * skeleton.get_bone_global_pose(skeleton.find_bone(who.PARTS.keys()[2]))).origin.y
	check(head > -0.05 and head < 0.6, "%s lies on the ground, its head %.2f m up" % [name, head])
	who.queue_free()
	await process_frame
