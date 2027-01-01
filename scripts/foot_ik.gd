class_name FootIK
extends SkeletonModifier3D
## Stands a creature's feet on the ground that is under each of them. Its animations were made for a flat
## floor at its own height, so on a slope or a step one foot would hang in the air and the other sink in.
##
## Each foot keeps the height over the ground that its animation gives it, so a step still lifts it; the
## whole body goes down till the lower foot can reach, and each leg bends at the knee to put its foot there,
## turned to lie along the ground.
##
## What is low and goes on four feet (a frog) lies along the ground whole: its body tilts and settles onto the
## plane its feet's ground makes, and its legs bend only for what that leaves.

const REACH := 0.45  # a foot goes no further than this up or down from where its animation has it
const REACH_LYING := 0.2
const UP := 0.15  # metres past its reach, over its own height and under, that ground is looked for
const DOWN := 0.25
const STEEP := 0.5  # ground whose normal rises less than this is a wall
const LIFTED := 0.18  # a foot this far up lies as its animation has it, not along the ground
const JOLT := 0.03  # ground this far from where the last look at it had it is a step: the foot eases onto it
const EASE := 12.0  # how fast, a second; and how fast the body follows its feet
const SEEN_TO := 45.0  # from further off nobody can tell


class Leg:
	var hip: int
	var knee: int
	var ankle: int
	var rest: float  # its ankle's height over its sole, metres
	var at := Vector3.ZERO  # where the animation had its foot, from the creature's own place
	var ground := Vector3.ZERO  # what is under it, and the ground's normal
	var normal := Vector3.UP
	var step := 0.0  # what is left to ease of a step up or down


var _who: PmoveCharacter3D  # an actor (addons/lite/actor.gd)
var _model: Node3D  # its child that the skeleton is in, which goes down with it
var _legs: Array[Leg] = []
var _hold := 0.0  # 0 as its animations have it, 1 on the ground
var _body := 0.0  # how far the body has gone, metres
var _lies := false  # along the ground, whole
var _up := Vector3.UP  # which way its body has as up: the ground's normal, if it lies along it
var _reach := REACH
var _looked_from := Transform3D(Basis(), Vector3.INF)  # where it lay when it last looked under its feet
var _made: Transform3D  # the model, as its scene has it


## legs: the names of each leg's hip, knee and ankle.
static func stand(who: PmoveCharacter3D, skeleton: Skeleton3D, legs: Array) -> void:
	_put(FootIK.new(), who, skeleton, legs)


## The same for what lies along the ground whole. legs: front left, front right, back left, back right.
static func lie(who: PmoveCharacter3D, skeleton: Skeleton3D, legs: Array) -> void:
	var feet := FootIK.new()
	feet._lies = true
	feet._reach = REACH_LYING
	_put(feet, who, skeleton, legs)


static func _put(feet: FootIK, who: PmoveCharacter3D, skeleton: Skeleton3D, legs: Array) -> void:
	feet._who = who
	feet._model = skeleton
	while feet._model.get_parent() != who:
		feet._model = feet._model.get_parent()
	feet._made = feet._model.transform
	var out := who.global_transform.affine_inverse() * skeleton.global_transform
	for names: Array in legs:
		var leg := Leg.new()
		leg.hip = skeleton.find_bone(names[0])
		leg.knee = skeleton.find_bone(names[1])
		leg.ankle = skeleton.find_bone(names[2])
		if leg.hip < 0 or leg.knee < 0 or leg.ankle < 0:
			push_warning("FootIK: no leg %s" % [names])
			feet.free()
			return
		leg.at = out * skeleton.get_bone_global_rest(leg.ankle).origin
		leg.rest = leg.at.y
		leg.ground = who.global_position
		feet._legs.append(leg)
	skeleton.add_child(feet)


func _process(delta: float) -> void:
	var camera := get_viewport().get_camera_3d()
	active = _who.is_visible_in_tree() and camera != null \
		and camera.global_position.distance_squared_to(_who.global_position) < SEEN_TO * SEEN_TO
	if not active:
		_hold = 0.0
		_body = 0.0
		_up = Vector3.UP
		_looked_from.origin = Vector3.INF
		_model.transform = _made
		return
	var down: bool = _who.on_floor and not _who.weightless
	_hold = move_toward(_hold, 1.0 if down else 0.0, delta * 8.0)
	# One that lies sits still for long: its ground is where it was.
	var look := not _lies or not _who.global_transform.is_equal_approx(_looked_from)
	_looked_from = _who.global_transform
	for leg in _legs:
		leg.step *= exp(-EASE * delta)
		if look:
			_look_under(leg)
	# In the air it is all as its animations have it.
	var ease_in := 1.0 - exp(-EASE * delta)
	if _lies:
		var ground := _plane() if down else Plane(Vector3.UP, _who.global_position)
		_up = _up.lerp(ground.normal, ease_in).normalized()
		var under: Vector3 = ground.intersects_ray(_who.global_position + Vector3.UP, Vector3.DOWN)
		_body = lerpf(_body, under.y - _who.global_position.y, ease_in)
		var turned := _who.global_basis.orthonormalized()
		var lean := turned.inverse() * Basis(_arc(Vector3.UP, _up)) * turned
		_model.transform = Transform3D(lean, Vector3.UP * _body) * _made
		return
	var lowest := INF
	for leg in _legs:
		lowest = minf(lowest, clampf(_height(leg, _who.global_transform * leg.at) - _who.global_position.y, -_reach, _reach))
	_body = lerpf(_body, lowest if down else 0.0, ease_in)
	_model.transform = _made.translated(Vector3.UP * _body)


## The plane the ground under four feet makes: along both its diagonals, midway between them.
func _plane() -> Plane:
	var on: Array[Vector3] = []
	var middle := Vector3.ZERO
	for leg in _legs:
		var at := _who.global_transform * leg.at
		at.y = _who.global_position.y + clampf(_height(leg, at) - _who.global_position.y, -_reach, _reach)
		on.append(at)
		middle += at / _legs.size()
	var normal := (on[3] - on[0]).cross(on[2] - on[1]).normalized()
	return Plane(normal if normal.y > 0.0 else -normal, middle)


## Finds the ground under a foot.
func _look_under(leg: Leg) -> void:
	var foot := _who.global_transform * leg.at
	var own := _who.global_position.y
	var query := PhysicsRayQueryParameters3D.create(Vector3(foot.x, own + _reach + UP, foot.z), Vector3(foot.x, own - _reach - DOWN, foot.z),
		_who.world_mask, [_who.get_rid()])
	var hit := _who.get_world_3d().direct_space_state.intersect_ray(query)
	var was := _height(leg, foot)
	if hit and hit.normal.y > STEEP and hit.position.y < own + _reach + UP - 0.01:
		leg.ground = hit.position
		leg.normal = hit.normal
	else:  # over an edge, or in a wall: as if its own floor went on
		leg.ground = Vector3(foot.x, own, foot.z)
		leg.normal = Vector3.UP
	var jolt := was - (_height(leg, foot))
	if _hold > 0.0 and absf(jolt) > JOLT:
		leg.step = clampf(leg.step + jolt, -_reach, _reach)


## The ground's height at a place near where it was found under a foot, a step eased.
func _height(leg: Leg, at: Vector3) -> float:
	var away := at - leg.ground
	return leg.ground.y - (away.x * leg.normal.x + away.z * leg.normal.z) / leg.normal.y + leg.step


func _process_modification_with_delta(_delta: float) -> void:
	var skeleton := get_skeleton()
	var out := skeleton.global_transform
	var inward := out.affine_inverse()
	var own := _who.global_position.y
	var floor_at := _who.global_position + Vector3.UP * _body
	for leg in _legs:
		var foot := skeleton.get_bone_global_pose(leg.ankle)
		var at := out * foot.origin
		var lift := (at - floor_at).dot(_up)  # over the floor the animation was made for
		leg.at = _who.global_transform.affine_inverse() * at
		if _hold <= 0.0:
			continue
		var on := _hold * (1.0 - smoothstep(leg.rest + 0.03, leg.rest + LIFTED, lift))
		var tilt := _arc(_up, leg.normal)
		tilt = Quaternion.IDENTITY.slerp(tilt, on)
		var to := at - _up * lift
		to.y = own + clampf(_height(leg, to) - own, -_reach, _reach)
		# Its ankle stands off a slope along the slope's normal, not straight up.
		to += _up * (lift - leg.rest) + tilt * _up * leg.rest
		to = at.lerp(to, _hold)
		var turn := (inward.basis.orthonormalized() * Basis(tilt) * out.basis.orthonormalized())
		_bend(skeleton, leg, foot, inward * to, turn, inward.basis * _who.global_basis.z)


## Puts a leg's ankle at a place, or as near as it reaches, its knee bending the way it did. All in the
## skeleton's own space.
func _bend(skeleton: Skeleton3D, leg: Leg, foot: Transform3D, to: Vector3, turn: Basis, forward: Vector3) -> void:
	var hip := skeleton.get_bone_global_pose(leg.hip)
	var knee := skeleton.get_bone_global_pose(leg.knee)
	var thigh := hip.origin.distance_to(knee.origin)
	var shin := knee.origin.distance_to(foot.origin)
	var old := (foot.origin - hip.origin).normalized()
	var way := to - hip.origin
	var length := clampf(way.length(), absf(thigh - shin) * 1.01, (thigh + shin) * 0.998)
	way = way.normalized()
	# Which way the knee stands out from the line of the leg: as the animation has it, or forward if straight.
	var out := knee.origin - hip.origin
	out = Quaternion(old, way) * (out - old * out.dot(old)) + forward.normalized() * 0.01 * thigh
	out = (out - way * out.dot(way)).normalized()
	var along := (thigh * thigh + length * length - shin * shin) / (2.0 * length)
	var bent := hip.origin + way * along + out * sqrt(maxf(thigh * thigh - along * along, 0.0))
	var ankle := hip.origin + way * length
	var turned := Basis(_arc(knee.origin - hip.origin, bent - hip.origin)) * hip.basis
	skeleton.set_bone_global_pose(leg.hip, Transform3D(turned, hip.origin))
	turned = Basis(_arc(foot.origin - knee.origin, ankle - bent)) * knee.basis
	skeleton.set_bone_global_pose(leg.knee, Transform3D(turned, bent))
	skeleton.set_bone_global_pose(leg.ankle, Transform3D(turn * foot.basis, ankle))


static func _arc(from: Vector3, to: Vector3) -> Quaternion:
	return Quaternion(from.normalized(), to.normalized())
