class_name Ragdoll
extends Node3D
## A creature's body, dead: loose in the world, till it has come to rest there. Its skeleton's bones are
## held by a dozen or so boxes, jointed, that fall and lie on whatever is there, each box as big as the part
## of the model that moves with it. They meet the world alone: not each other, nor anyone alive.
##
## Not Godot's own PhysicalBone3D, for a skeleton that is scaled, as every one of ours is, throws those off,
## and their joints can bend no more one way than the other, so knees would go backwards.

const DENSITY := 500.0
const LIGHTEST := 0.04  # of the heaviest part's mass: joints can't hold a thing far lighter than what pulls it
const ANGULAR_DAMP := 4.0  # or what hangs from its joints touching nothing swings on and on,
const STIFFENS := 3.0  # and so much more each second after the first,
const STIFFEST := 10.0
const STILL := 0.015  # it has come to rest when no part goes further than this, metres,
const STILL_FOR := 0.3  # in so long, seconds

## The boxes of each model already measured, by its mesh.
static var _measured := {}

var _skeleton: Skeleton3D
var _parts: Dictionary
var _velocity: Vector3
var _blow: Vector3
var _mask: int
var _poses: Array[Transform3D] = []  # every bone as it was last seen alive, in the skeleton's space
var _bodies: Array[RigidBody3D] = []
var _holders := PackedInt32Array()  # which body each hangs from, -1 for the first
var _held_at: Array[Vector3] = []  # where on that, and where on itself
var _held_by: Array[Vector3] = []
var _rides := PackedInt32Array()  # which body each bone goes with
var _on_body: Array[Transform3D] = []  # and where on it
var _joints: Array[RID] = []
var _waited := 0
var _fallen_for := 0.0
var _still_for := 0.0
var _were: Array[Vector3] = []


## Lets a body fall. parts: what it is made of, each by the bone that carries it, a part always after the one it
## hangs from: {bone: {of: that part, "" for the first; swing, twist: how far it turns there, in degrees; bend: about
## which middle, in degrees back (or, under 0, forward) from how the skeleton rests; with: more bones that go with
## it}}. A bone that is in none goes with what it hangs from. velocity is the whole body's; blow is what the first
## two parts, its trunk, get besides.
static func fall(who: Node3D, skeleton: Skeleton3D, parts: Dictionary, mask: int, velocity: Vector3, blow: Vector3) -> Ragdoll:
	var doll := Ragdoll.new()
	doll._skeleton = skeleton
	doll._parts = parts
	doll._mask = mask
	doll._velocity = velocity
	doll._blow = blow
	# As it is seen, its feet on the ground (FootIK), which only shows as the skeleton is updated.
	skeleton.skeleton_updated.connect(doll._see, CONNECT_ONE_SHOT)
	who.add_child(doll)
	return doll


## Measures a model ahead of its first death, which would otherwise wait for it.
static func measure(skeleton: Skeleton3D, parts: Dictionary) -> Array[AABB]:
	for node in skeleton.get_children():
		var model := node as MeshInstance3D
		if model == null or model.skin == null:
			continue
		if not _measured.has(model.mesh):
			_measured[model.mesh] = _boxes(skeleton, model, parts)
		return _measured[model.mesh]
	return []


func _see() -> void:
	for i in _skeleton.get_bone_count():
		_poses.append(_skeleton.get_bone_global_pose(i))


func _physics_process(delta: float) -> void:
	if _bodies.is_empty():
		_waited += 1
		if _poses.is_empty() and _waited > 2:  # too far off to be updated
			_see()
		if not _poses.is_empty():
			_let_go()
		return
	_pose()
	_fallen_for += delta
	for body in _bodies:
		body.angular_damp = minf(ANGULAR_DAMP + maxf(_fallen_for - 1.0, 0.0) * STIFFENS, STIFFEST)
	_still_for += delta
	for i in _bodies.size():
		if _bodies[i].global_position.distance_to(_were[i]) > STILL:
			_still_for = 0.0
			break
	if _still_for == 0.0:
		for i in _bodies.size():
			_were[i] = _bodies[i].global_position
	if _still_for > STILL_FOR:
		_rest()


## Its bones become bodies.
func _let_go() -> void:
	for node in _skeleton.get_children():
		if node is SkeletonModifier3D:
			node.queue_free()
	var boxes := measure(_skeleton, _parts)
	if boxes.is_empty():
		queue_free()
		return
	var names := _parts.keys()
	var out := _skeleton.global_transform
	var size := out.basis.get_scale().x
	var heaviest := 0.0
	for box in boxes:
		heaviest = maxf(heaviest, box.get_volume())
	var material := PhysicsMaterial.new()
	material.friction = 1.0
	var bones := PackedInt32Array()
	for i in names.size():
		var bone := _skeleton.find_bone(names[i])
		var box := boxes[i]
		bones.append(bone)
		var at := out * _poses[bone]
		var body := RigidBody3D.new()
		body.top_level = true
		body.transform = Transform3D(at.basis.orthonormalized(), at * box.get_center())
		body.mass = maxf(box.get_volume(), heaviest * LIGHTEST) * size * size * size * DENSITY
		body.physics_material_override = material
		body.angular_damp = ANGULAR_DAMP
		body.collision_layer = 0
		body.collision_mask = _mask
		body.linear_velocity = _velocity + (_blow if i < 2 else Vector3.ZERO)
		var shape := CollisionShape3D.new()
		shape.shape = BoxShape3D.new()
		shape.shape.size = box.size * size
		body.add_child(shape)
		add_child(body)
		_bodies.append(body)
		_were.append(body.position)
	_rides = _parts_of(_skeleton, _parts)
	for i in _poses.size():
		_on_body.append(_bodies[_rides[i]].transform.affine_inverse() * out * _poses[i])
	for i in names.size():
		var part: Dictionary = _parts[names[i]]
		var holder := names.find(part.of)
		_holders.append(holder)
		var at := (out * _poses[bones[i]]).origin
		_held_by.append(_bodies[i].transform.affine_inverse() * at)
		_held_at.append(_bodies[holder].transform.affine_inverse() * at if holder >= 0 else Vector3.ZERO)
		if holder >= 0:
			_join(part, bones[i], bones[holder], i)
	_free_from_world()


## Gets out of the world what of it was in it as it died, a foot that stood in a slope say, where it would be stuck.
func _free_from_world() -> void:
	var space := get_world_3d().direct_space_state
	var query := PhysicsShapeQueryParameters3D.new()
	query.collision_mask = _mask
	for body in _bodies:
		query.shape = (body.get_child(0) as CollisionShape3D).shape
		for turn in 4:
			query.transform = body.transform
			var met := space.collide_shape(query, 4)
			var out := Vector3.ZERO
			for i in range(0, met.size() - 1, 2):
				if met[i + 1].distance_squared_to(met[i]) > out.length_squared():
					out = met[i + 1] - met[i]
			if out.length() < 0.001:
				break
			# The way its trunk is, as that is in the open.
			body.position += out if out.dot(_bodies[0].position - body.position) >= 0.0 else -out


## Holds a part to the one it hangs from, at its bone's own place. A joint lets it swing so far each way from a middle,
## and that is its own bend from how the skeleton rests, whatever pose it died in.
func _join(part: Dictionary, bone: int, parent: int, i: int) -> void:
	# Our bones run along their z, and a joint twists about its x.
	var own := Basis(Vector3(0, 0, 1), Vector3(0, 1, 0), Vector3(-1, 0, 0))
	var rest := _skeleton.get_bone_global_rest(bone).basis.orthonormalized()
	var middle := Basis(Vector3.RIGHT, deg_to_rad(part.bend)) * rest * own
	var held := _skeleton.get_bone_global_rest(parent).basis.orthonormalized().inverse() * middle
	var joint := PhysicsServer3D.joint_create()
	PhysicsServer3D.joint_make_cone_twist(joint, _bodies[_holders[i]].get_rid(), Transform3D(held, _held_at[i]),
		_bodies[i].get_rid(), Transform3D(own, _held_by[i]))
	PhysicsServer3D.cone_twist_joint_set_param(joint, PhysicsServer3D.CONE_TWIST_JOINT_SWING_SPAN, deg_to_rad(part.swing))
	PhysicsServer3D.cone_twist_joint_set_param(joint, PhysicsServer3D.CONE_TWIST_JOINT_TWIST_SPAN, deg_to_rad(part.twist))
	_joints.append(joint)


## Shows the skeleton as its bodies are, but for a joint that a fall has pulled open, which stays closed to see.
func _pose() -> void:
	var inward := _skeleton.global_transform.affine_inverse()
	var shown: Array[Transform3D] = []
	for i in _bodies.size():
		var at := _bodies[i].global_transform
		if _holders[i] >= 0:
			at.origin = shown[_holders[i]] * _held_at[i] - at.basis * _held_by[i]
		shown.append(at)
	for i in _poses.size():
		_poses[i] = inward * shown[_rides[i]] * _on_body[i]
	for i in _poses.size():
		var parent := _skeleton.get_bone_parent(i)
		_skeleton.set_bone_pose(i, _poses[i] if parent < 0 else _poses[parent].affine_inverse() * _poses[i])


## It lies as it is from now on, and costs nothing.
func _rest() -> void:
	set_physics_process(false)
	_free_joints()
	for body in _bodies:
		body.queue_free()


func _free_joints() -> void:
	for joint in _joints:
		PhysicsServer3D.free_rid(joint)
	_joints.clear()


func _exit_tree() -> void:
	_free_joints()


## Which part each bone goes with.
static func _parts_of(skeleton: Skeleton3D, parts: Dictionary) -> PackedInt32Array:
	var of := {}
	var names := parts.keys()
	for i in names.size():
		of[names[i]] = i
		for more: String in parts[names[i]].get("with", []):
			of[more] = i
	var out := PackedInt32Array()
	for i in skeleton.get_bone_count():
		var parent := skeleton.get_bone_parent(i)
		out.append(of.get(skeleton.get_bone_name(i), out[parent] if parent >= 0 else 0))
	return out


## The box about all of a model that goes with each part, in its bone's space.
static func _boxes(skeleton: Skeleton3D, model: MeshInstance3D, parts: Dictionary) -> Array[AABB]:
	var rides := _parts_of(skeleton, parts)
	var names := parts.keys()
	var out: Array[AABB] = []
	out.resize(names.size())
	var begun := {}
	# From each of the skin's bones as it was made to the bone that carries its part.
	var into: Array[Transform3D] = []
	var part_of := PackedInt32Array()
	for bind in model.skin.get_bind_count():
		var bone := model.skin.get_bind_bone(bind)
		if bone < 0:
			bone = skeleton.find_bone(model.skin.get_bind_name(bind))
		var carrier := skeleton.find_bone(names[rides[bone]])
		part_of.append(rides[bone])
		into.append(skeleton.get_bone_global_rest(carrier).affine_inverse() * skeleton.get_bone_global_rest(bone)
			* model.skin.get_bind_pose(bind))
	for surface in model.mesh.get_surface_count():
		var arrays := model.mesh.surface_get_arrays(surface)
		var places: PackedVector3Array = arrays[Mesh.ARRAY_VERTEX]
		var binds: PackedInt32Array = arrays[Mesh.ARRAY_BONES]
		var weights: PackedFloat32Array = arrays[Mesh.ARRAY_WEIGHTS]
		var each := binds.size() / places.size()
		for i in places.size():
			var most := i * each
			for k in range(most + 1, (i + 1) * each):
				if weights[k] > weights[most]:
					most = k
			var part := part_of[binds[most]]
			var place := into[binds[most]] * places[i]
			out[part] = out[part].expand(place) if begun.has(part) else AABB(place, Vector3.ZERO)
			begun[part] = true
	return out
