extends SceneTree
## Checks that the soldiers' eyes lie within their lids, and that they blink, and stop when they are killed:
## godot --headless --fixed-fps 60 --path . -s res://tools/test_soldier_eyes.gd

const SECONDS := 40

var fails := 0


func _initialize() -> void:
	_play()


func check(ok: bool, what: String) -> void:
	print("%s: %s" % ["ok" if ok else "FAIL", what])
	if not ok:
		fails += 1


func _play() -> void:
	await process_frame
	seed(1)
	var scene: PackedScene = load("res://scenes/entities/soldier.tscn")
	var soldiers: Array[Node] = []
	for i in 3:
		var soldier := scene.instantiate()
		soldier.setup({"targetname": ["Bob", "Fred", "Jeff"][i], "body": str(i)})
		soldier.position.x = i * 3.0
		root.add_child(soldier)
		soldier.set_physics_process(false)  # there is no ground here
		soldiers.append(soldier)
	_lids(soldiers[0])

	var blinks := [0, 0, 0]
	var was := [0.0, 0.0, 0.0]
	var most := [0.0, 0.0, 0.0]
	var shut := 0
	var together := 0
	for frame in SECONDS * 60:
		await process_frame
		var closed := 0
		for i in 3:
			var now: float = _shut(soldiers[i])
			if now > 0.5 and was[i] <= 0.5:
				blinks[i] += 1
			most[i] = maxf(most[i], now)
			closed += int(now > 0.5)
			was[i] = now
		shut += closed
		together += int(closed == 3)
	for i in 3:
		check(blinks[i] >= SECONDS / 8 and blinks[i] <= SECONDS / 2, "%s blinks (%d times in %d s)" % [
			soldiers[i].soldier_name, blinks[i], SECONDS])
		check(most[i] > 0.99, "his lids shut all the way (%.2f)" % most[i])
	check(shut < SECONDS * 60 * 3 / 10, "their eyes are open nearly all the time (shut %d frames of %d)" % [shut, SECONDS * 180])
	check(together < SECONDS, "they do not blink as one")

	while _shut(soldiers[0]) < 0.5:
		await process_frame
	soldiers[0].blink.stop()  # as he does when he is killed
	var after := 0.0
	for frame in 600:
		await process_frame
		after = maxf(after, _shut(soldiers[0]))
	check(after == 0.0, "stopped in the middle of a blink, his eyes are open and stay so")
	print("%d failed" % fails)
	quit(1 if fails else 0)


func _shut(soldier: Node) -> float:
	return soldier.blink.mesh.get_blend_shape_value(soldier.blink.mesh.find_blend_shape_by_name(Blink.SHAPE))


## Each lid's corners are further from the middle of its eye than any of the ball's, open and shut, so that the ball
## shows only between them; and the ball is round, so that it does so whichever way he looks.
func _lids(soldier: Node) -> void:
	var mesh: MeshInstance3D = soldier.blink.mesh
	var arrays := mesh.mesh.surface_get_arrays(0)
	var moved: PackedVector3Array = mesh.mesh.surface_get_blend_shape_arrays(0)[0][Mesh.ARRAY_VERTEX]
	var at: PackedVector3Array = arrays[Mesh.ARRAY_VERTEX]
	var bones: PackedInt32Array = arrays[Mesh.ARRAY_BONES]
	var weights: PackedFloat32Array = arrays[Mesh.ARRAY_WEIGHTS]
	var each := bones.size() / at.size()
	for side: String in ["Bip01 L Eye", "Bip01 R Eye"]:
		var bone: int = -1
		for bind in mesh.skin.get_bind_count():
			if mesh.skin.get_bind_name(bind) == side or mesh.skin.get_bind_bone(bind) == soldier.skeleton.find_bone(side):
				bone = bind
		var middle: Vector3 = mesh.skin.get_bind_pose(bone).affine_inverse().origin
		var least := INF
		var most := 0.0
		var lid := INF
		for i in at.size():
			if bones[i * each] == bone and weights[i * each] > 0.5:
				least = minf(least, at[i].distance_to(middle))
				most = maxf(most, at[i].distance_to(middle))
		for i in at.size():
			if at[i].distance_to(moved[i]) > 0.05 and at[i].distance_to(middle) < 1.0:
				if at[i].distance_to(middle) > 0.68:  # not the edge that is turned in to the ball
					lid = minf(lid, minf(at[i].distance_to(middle), moved[i].distance_to(middle)))
		check(most - least < 0.05, "%s is round (%.3f to %.3f)" % [side, least, most])
		check(lid > most and lid < 1.0, "his lids are outside it, open and shut (%.3f)" % lid)
