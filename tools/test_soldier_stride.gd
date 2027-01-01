extends SceneTree
## Checks that a soldier goes as fast as his feet do in his animations, so that they don't slide:
## godot --headless --path . -s res://tools/test_soldier_stride.gd

const LOOKS := 200  # at each foot, through an animation
const DOWN := 0.03  # metres: a sole this near the floor is on it
const WITHIN := 0.15  # of the feet's speed

var fails := 0


func _initialize() -> void:
	_play()


func check(ok: bool, what: String) -> void:
	print("%s: %s" % ["ok" if ok else "FAIL", what])
	if not ok:
		fails += 1


func _play() -> void:
	await process_frame
	var soldier: SoldierLook = load("res://scenes/entities/soldier.tscn").instantiate()
	soldier.setup({"targetname": "Jeff", "body": "2"})
	root.add_child(soldier)
	soldier.set_physics_process(false)  # there is no ground here
	soldier.set_process(false)
	for going in [
		["walking", Soldier.Anim.WALKING, Soldier.WALK_SPEED],
		["running", Soldier.Anim.RUNNING, Soldier.RUN_SPEED],
		["charging", Soldier.Anim.CHARGING, Soldier.RUN_SPEED],
	]:
		var feet := _feet_speed(soldier, soldier._anim_name(going[1]))
		check(absf(going[2] - feet) <= WITHIN * feet, "%s, he goes %.2f m/s and his feet %.2f" % [going[0], going[2], feet])
	print("%d failed" % fails)
	quit(1 if fails else 0)


## How fast an animation's feet go back along the floor while they are on it, metres a second: the mean of both.
func _feet_speed(soldier: SoldierLook, anim: String) -> float:
	var skeleton := soldier.skeleton
	var player := soldier.animation_player
	var length := player.get_animation(anim).length
	var back := 0.0
	var time := 0.0
	player.play(anim)
	for names: Array in SoldierLook.LEGS:
		var ankle := skeleton.find_bone(names[2])
		var rest := skeleton.global_transform * skeleton.get_bone_global_rest(ankle)
		# The ball of his foot, on his sole: the last of it to leave the floor.
		var ball := rest.affine_inverse() * Vector3(rest.origin.x, 0.0, rest.origin.z + 0.1)
		var was := Vector3.INF
		for i in LOOKS + 1:
			player.seek(length * i / LOOKS, true)
			var at := skeleton.global_transform * skeleton.get_bone_global_pose(ankle) * ball
			if was.is_finite() and maxf(at.y, was.y) < DOWN and at.z < was.z:
				back += was.z - at.z
				time += length / LOOKS
			was = at
	return back / time if time > 0.0 else 0.0
