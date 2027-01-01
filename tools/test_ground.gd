extends SceneTree
## Checks that the frogs lie along the ground with all four feet on it, and that the ground before the cellar's door
## is level: godot --headless --fixed-fps 60 --path . -s res://tools/test_ground.gd

const SPOTS := 40  # a frog on each
const OFF := 0.02  # metres a foot may be off the ground
const TURNED := 6.0  # degrees a frog may be from lying along it, feet and ground being uneven

var fails := 0


func _initialize() -> void:
	_play()


func check(ok: bool, what: String) -> void:
	print("%s: %s" % ["ok" if ok else "FAIL", what])
	if not ok:
		fails += 1


## The ground under a place, and its normal; {} where there is none.
func under(at: Vector3, from := 3.0) -> Dictionary:
	var query := PhysicsRayQueryParameters3D.create(at + Vector3.UP * from, at + Vector3.DOWN * 6.0, 1)
	return root.world_3d.direct_space_state.intersect_ray(query)


func _play() -> void:
	seed(3)
	change_scene_to_file("res://scenes/levels/island.tscn")
	for i in 90:
		await physics_frame
	await _frogs()
	_cellar()
	print("%d failed" % fails)
	quit(1 if fails else 0)


func _frogs() -> void:
	var spawner := current_scene.get_node(^"AmbientSpawner")
	spawner.set_process(false)  # or it would fetch back those far from the player
	var camera := Camera3D.new()
	current_scene.add_child(camera)
	camera.make_current()
	var level := 0
	var steepest := 0.0
	var worst_foot := 0.0
	var worst_turn := 0.0
	var bare_foot := 0.0  # with no FootIK
	for i in SPOTS:
		var at := Vector3.ZERO
		var ground := {}
		while ground.is_empty() or ground.position.y < -4.5 or ground.normal.y < 0.8 or not "Terrain" in str(ground.collider.get_path()):
			at = Vector3(randf_range(-70.0, 70.0), 0.0, randf_range(-70.0, 70.0))
			ground = under(at, 50.0)  # from over the roofs, as the spawner looks
		var frog: Frog = spawner._create_frog()
		frog.global_position = ground.position + Vector3.UP * 0.1
		frog.rotation.y = randf() * TAU
		camera.global_position = ground.position + Vector3(0.0, 2.0, 4.0)
		# Till it has sat still for a second: it hops when it likes.
		var sat := 0
		while sat < 60:
			await physics_frame
			await process_frame
			sat = sat + 1 if frog.current_state == Frog.State.IDLE and frog.on_floor else 0
			camera.global_position = frog.global_position + Vector3(0.0, 2.0, 4.0)
		frog.set_physics_process(false)
		var skeleton: Skeleton3D = frog.find_children("*", "Skeleton3D", true, false)[0]
		var feet: FootIK = skeleton.get_children().filter(func(child: Node) -> bool: return child is FootIK)[0]
		var on: Array[float] = []
		var normals: Array[Vector3] = []  # the ground's, under each foot
		var measure := func() -> void:
			on.clear()
			normals.clear()
			for leg: FootIK.Leg in feet._legs:
				var ankle := skeleton.global_transform * skeleton.get_bone_global_pose(leg.ankle).origin
				var below := under(ankle)
				on.append((ankle - below.position).dot(below.normal) - leg.rest if below else INF)
				normals.append(below.normal if below else Vector3.DOWN)
		feet.modification_processed.connect(measure)
		await process_frame
		await process_frame
		feet.modification_processed.disconnect(measure)
		for off in on:
			worst_foot = maxf(worst_foot, absf(off))
		var body: Basis = frog.get_child(0).global_basis.orthonormalized()
		var up := body.z  # its model lies on its back, turned upright by its parent's -90 degrees
		var slope: Vector3 = under(frog.global_position).normal
		var turn := rad_to_deg(up.angle_to(normals[0] + normals[1] + normals[2] + normals[3]))
		worst_turn = maxf(worst_turn, turn)
		steepest = maxf(steepest, rad_to_deg(slope.angle_to(Vector3.UP)))
		if on.size() == 4:
			level += 1
		# As it was: flat, at its own height.
		var made: Transform3D = frog.global_transform * feet._made * feet._model.global_transform.affine_inverse() * skeleton.global_transform
		for leg: FootIK.Leg in feet._legs:
			var flat := made * skeleton.get_bone_global_rest(leg.ankle).origin
			var below := under(flat)
			if below:
				bare_foot = maxf(bare_foot, absf((flat - below.position).dot(below.normal) - leg.rest))
		if OS.is_stdout_verbose():
			print("%s slope %.1f turned off %.1f feet %s" % [frog.global_position, rad_to_deg(slope.angle_to(Vector3.UP)), turn, on])
		frog.queue_free()
	print("%d frogs, on slopes up to %.1f degrees; a foot without FootIK up to %.3f m off" % [level, steepest, bare_foot])
	check(level == SPOTS, "every frog's feet were seen")
	check(steepest > 20.0, "some are on a hillside")
	check(worst_foot < OFF, "their feet are on the ground (%.3f m off at most)" % worst_foot)
	check(worst_turn < TURNED, "they lie along it (%.1f degrees off at most)" % worst_turn)


## From where the hill ends to the door's edge (in metres as in island.map, half a turn from the world), no step.
func _cellar() -> void:
	var worst := 0.0
	var where := ""
	for x: float in [22.0, 23.1, 23.9, 24.7, 25.5, 26.3, 27.1, 28.1, 29.1]:
		var was := NAN
		var z := -85.03
		while z < -80.45:
			var ground := under(Vector3(-x, 0.0, -z))
			var y: float = ground.position.y if ground else INF
			if not is_nan(was) and absf(y - was) > worst:
				worst = absf(y - was)
				where = "x %.2f, z %.2f" % [x, z]
			was = y
			z += 0.1
	check(worst < 0.06, "the ground before the cellar's door has no step (%.3f m at most, at %s)" % [worst, where])
	var hole := under(Vector3(-24.83, 0.0, 78.63))
	check(hole and hole.position.y < -4.3 and not "Terrain" in str(hole.collider.get_path()), "the cellar is open")
