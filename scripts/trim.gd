class_name Trim
extends RefCounted
## Dressed stone on the masonry walls, on the desktop (Surfaces.enabled): a course of capstones laid
## along the top of each free-standing wall (one whose top is a narrow strip between two outside
## corners, GoldSrcEdges), block by block and standing proud of both faces, and corner stones up each
## outside corner where two masonry faces meet, long and short in turn. All in the wall's own stone.
## Visual only: the walls still collide where the map has them.

## How far the coping stands out from each face and above the top, and how deep it reaches down
## the faces (metres).
const OVERHANG := 0.07
const RISE := 0.09
const DROP := 0.16
## A capstone's length, and the joint between two.
const BLOCK := 0.6
const JOINT := 0.012
## Corner stones: each course's height, its long and short sides along the faces, how far it
## stands proud of them, and the shortest corner that gets them.
const QUOIN_HEIGHT := 0.34
const QUOIN_LONG := 0.48
const QUOIN_SHORT := 0.26
const QUOIN_PROUD := 0.025
const QUOIN_MIN := 0.9
## The widest top that counts as a wall's (a wider one is a floor or a ledge).
const WIDEST := 1.4


## The coping along `map_root`'s free-standing masonry walls, as MeshInstance3Ds under a new node
## added to `parent`. Rubble.SHEDS says which textures are masonry.
static func build(parent: Node3D, map_root: Node) -> Node3D:
	if not map_root.has_meta("goldsrc_edges"):
		return null
	var t := Time.get_ticks_msec()
	var info: Dictionary = map_root.get_meta("goldsrc_edges")
	var a: PackedVector3Array = info.a
	var b: PackedVector3Array = info.b
	var inward: PackedVector3Array = info.inward
	var normal: PackedVector3Array = info.normal
	var other: PackedVector3Array = info.other_normal
	var kind: PackedInt32Array = info.kind
	var across: PackedStringArray = info.other_texture
	# The tops' outside edges: a flat top meeting a face that drops away.
	var tops: Array[int] = []
	for i in a.size():
		if kind[i] > 0 and normal[i].y > 0.95 and absf(other[i].y) < 0.2 and across[i] in Rubble.SHEDS:
			tops.append(i)
	var textures := Rubble._map_textures(map_root)
	var boxes := []  # [texture, eight corners]
	var laid := 0
	for i in tops:
		# The other side of the same top: level with it, facing back, a wall's thickness across.
		var width := INF
		for j in tops:
			if j == i or absf(a[j].y - a[i].y) > 0.02 or inward[j].dot(inward[i]) > -0.98:
				continue
			var across_top := (a[j] - a[i]).dot(inward[i])
			if across_top <= 0.05 or across_top > WIDEST:
				continue
			# Side by side along the wall, not just parallel somewhere.
			var dir := (b[i] - a[i]).normalized()
			var lo := minf((a[j] - a[i]).dot(dir), (b[j] - a[i]).dot(dir))
			var hi := maxf((a[j] - a[i]).dot(dir), (b[j] - a[i]).dot(dir))
			if hi <= 0.0 or lo >= a[i].distance_to(b[i]):
				continue
			width = minf(width, across_top)
		if width == INF:
			continue
		var tex := across[i]
		if not textures.has(tex):
			continue
		_course(boxes, tex, a[i], b[i], inward[i], width * 0.5)
		laid += 1
	var quoins := _quoins(boxes, info, textures)
	var node := Node3D.new()
	node.name = "Trim"
	parent.add_child(node)
	var tools := _build(boxes, map_root)  # texture -> SurfaceTool
	for tex: String in tools:
		var st: SurfaceTool = tools[tex]
		st.generate_normals()
		var mi := MeshInstance3D.new()
		mi.mesh = st.commit()
		mi.material_override = Rubble._map_material(textures[tex], 0.12, false)
		# The maps' layer, so it takes the lights the map takes and not those baked into it; the
		# grass needn't keep clear of it, as it does of the map.
		mi.layers = 2
		mi.set_meta("keeps_ground_cover", true)
		node.add_child(mi)
	print("Trim: coping on %d wall tops, %d corner stones in %d ms" % [laid, quoins, Time.get_ticks_msec() - t])
	return node


## One side's half of the coping along a top edge from p to q, block by block: each box from the
## wall's middle line (`half` in from the edge) out past the face, from below the top to above it,
## the first and last carried on past the ends so the corners close. Each block sits a touch
## differently, as laid stone does.
static func _course(boxes: Array, tex: String, p: Vector3, q: Vector3, into: Vector3, half: float) -> void:
	var dir := (q - p).normalized()
	var length := p.distance_to(q) + OVERHANG * 2.0
	var start := p - dir * OVERHANG
	var blocks := maxi(1, roundi(length / BLOCK))
	var step := length / blocks
	# Both halves of a top must agree, so the jitter comes from where the block is, not from order.
	for k in blocks:
		var a := start + dir * (step * k + (JOINT * 0.5 if k > 0 else 0.0))
		var b := start + dir * (step * (k + 1) - (JOINT * 0.5 if k < blocks - 1 else 0.0))
		var mid := (a + b) * 0.5
		var h := _jitter(mid, 1.0)
		var o := _jitter(mid, 2.0)
		var rise := RISE * (0.8 + 0.4 * h)
		var outer := -into * OVERHANG * (0.75 + 0.5 * o)
		boxes.append([tex, [
			a + outer + Vector3.DOWN * DROP, b + outer + Vector3.DOWN * DROP,
			b + into * half + Vector3.DOWN * DROP, a + into * half + Vector3.DOWN * DROP,
			a + outer + Vector3.UP * rise, b + outer + Vector3.UP * rise,
			b + into * half + Vector3.UP * rise, a + into * half + Vector3.UP * rise,
		]])


## Corner stones up the outside corners where two masonry faces meet square, upright.
static func _quoins(boxes: Array, info: Dictionary, textures: Dictionary) -> int:
	var a: PackedVector3Array = info.a
	var b: PackedVector3Array = info.b
	var inward: PackedVector3Array = info.inward
	var normal: PackedVector3Array = info.normal
	var other: PackedVector3Array = info.other_normal
	var kind: PackedInt32Array = info.kind
	var texture: PackedStringArray = info.texture
	var across: PackedStringArray = info.other_texture
	var done := {}  # corner and course -> true: each corner shows up from both its faces
	var laid := 0
	for i in a.size():
		if kind[i] <= 0 or absf(normal[i].y) > 0.1 or absf(other[i].y) > 0.1:
			continue
		if absf(normal[i].dot(other[i])) > 0.2 or absf((b[i] - a[i]).normalized().y) < 0.98:
			continue
		var tex := texture[i]
		if not tex in Rubble.SHEDS or not across[i] in Rubble.SHEDS or not textures.has(tex):
			continue
		var lo := minf(a[i].y, b[i].y)
		var hi := maxf(a[i].y, b[i].y)
		if hi - lo < QUOIN_MIN:
			continue
		# The faces run `inward` from the corner (this one) and back along the other's normal.
		var u := inward[i]
		var v := -normal[i]
		var corner := Vector3(a[i].x, 0.0, a[i].z)
		var key_xz := Vector2i(roundi(corner.x * 20.0), roundi(corner.z * 20.0))
		var proud := normal[i] * QUOIN_PROUD + other[i] * QUOIN_PROUD
		var first := ceili(lo / QUOIN_HEIGHT - 0.01)
		var last := floori(hi / QUOIN_HEIGHT + 0.01) - 1
		for course in range(first, last + 1):
			var key := Vector3i(key_xz.x, key_xz.y, course)
			if done.has(key):
				continue
			done[key] = true
			var y0 := course * QUOIN_HEIGHT + JOINT * 0.5
			var y1 := (course + 1) * QUOIN_HEIGHT - JOINT * 0.5
			# Long on one face and short on the other, swapping each course; which face is which
			# goes by the corner's own two faces, not by which side found it.
			var flip := (course % 2 == 0) == (u.x + u.z * 0.5 > v.x + v.z * 0.5)
			var lu := (QUOIN_LONG if flip else QUOIN_SHORT) * (0.9 + 0.2 * _jitter(Vector3(corner.x, y0, corner.z), 3.0))
			var lv := (QUOIN_SHORT if flip else QUOIN_LONG) * (0.9 + 0.2 * _jitter(Vector3(corner.x, y0, corner.z), 4.0))
			var o := corner + proud
			var depth := 0.06  # into the wall, past both faces
			var c := []
			for yy in [y0, y1]:
				var base := Vector3(o.x, yy, o.z)
				c.append(base)
				c.append(base + u * (lu + QUOIN_PROUD))
				c.append(base + u * (lu + QUOIN_PROUD) + v * (depth + QUOIN_PROUD))
				c.append(base + v * (depth + QUOIN_PROUD))
			# Two blocks make the stone's L: one along this face, one along the other.
			boxes.append([tex, c])
			var leg := []
			for yy in [y0, y1]:
				var base := Vector3(o.x, yy, o.z)
				leg.append(base)
				leg.append(base + u * (depth + QUOIN_PROUD))
				leg.append(base + u * (depth + QUOIN_PROUD) + v * (lv + QUOIN_PROUD))
				leg.append(base + v * (lv + QUOIN_PROUD))
			boxes.append([tex, leg])
			laid += 1
	return laid


## A value in 0..1 that depends only on where p is.
static func _jitter(p: Vector3, salt: float) -> float:
	var h := sin(p.x * 12.9898 + p.y * 78.233 + p.z * 37.719 + salt * 19.19) * 43758.5453
	return h - floorf(h)


const FACES := [[4, 5, 6, 7], [3, 2, 1, 0], [0, 1, 5, 4], [2, 3, 7, 6], [3, 0, 4, 7], [1, 2, 6, 5]]


## The blocks as meshes, a SurfaceTool per texture, each face in the map's baked light where it
## lies and with its sky's share (GoldSrcEdges.light), for shaders/map_stone.
static func _build(boxes: Array, map_root: Node) -> Dictionary:
	var points := PackedVector3Array()
	var normals := PackedVector3Array()
	for box: Array in boxes:
		var c: Array = box[1]
		var centre := _centre(c)
		for f in FACES:
			var mid: Vector3 = (c[f[0]] + c[f[2]]) * 0.5
			points.append(mid)
			normals.append((mid - centre).normalized())
	var light := GoldSrcEdges.light(map_root, points, normals) if not points.is_empty() else PackedColorArray()
	var n := points.size()
	var tools := {}
	for i in boxes.size():
		# A face that no face of the map turns toward here (a top under nothing, an underside)
		# takes the block's other faces' light, a little dimmer.
		var mean := Color(0, 0, 0)
		var mean_sky := Color(0, 0, 0)
		var found := 0
		for k in 6:
			if light[n + i * 6 + k].a >= 0.0:
				mean += light[i * 6 + k]
				mean_sky += light[n + i * 6 + k]
				found += 1
		mean = mean / maxf(found, 1) * 0.8 if found > 0 else Color(1, 1, 1)
		mean_sky = mean_sky / maxf(found, 1) if found > 0 else Color(1, 0, 0)
		var tex: String = boxes[i][0]
		if not tools.has(tex):
			var st := SurfaceTool.new()
			st.begin(Mesh.PRIMITIVE_TRIANGLES)
			st.set_smooth_group(-1)
			st.set_custom_format(0, SurfaceTool.CUSTOM_RG_FLOAT)
			tools[tex] = st
		var colours := []
		var shares := []
		for k in 6:
			var hit := light[n + i * 6 + k].a >= 0.0
			var l: Color = light[i * 6 + k] if hit else mean
			var sky: Color = light[n + i * 6 + k] if hit else mean_sky
			colours.append(Color(minf(l.r * 0.5, 1.0), minf(l.g * 0.5, 1.0), minf(l.b * 0.5, 1.0)))
			shares.append(Color(sky.r, sky.g, 0.0, 0.0))
		_box(tools[tex], boxes[i][1], colours, shares)
	return tools


static func _centre(c: Array) -> Vector3:
	var centre := Vector3.ZERO
	for v: Vector3 in c:
		centre += v
	return centre / 8.0


## A six-sided block from its eight corners: four along the bottom, then the four above them, each
## face in its colour and with its sky's share.
static func _box(st: SurfaceTool, c: Array, colours: Array, shares: Array) -> void:
	var centre := _centre(c)
	for fi in FACES.size():
		var f: Array = FACES[fi]
		st.set_color(colours[fi])
		st.set_custom(0, shares[fi])
		var v0: Vector3 = c[f[0]]
		var v1: Vector3 = c[f[1]]
		var v2: Vector3 = c[f[2]]
		var v3: Vector3 = c[f[3]]
		# Godot's front faces wind clockwise seen from outside.
		var n := (v1 - v0).cross(v2 - v0)
		if n.dot((v0 + v2) * 0.5 - centre) > 0.0:
			for v in [v0, v2, v1, v0, v3, v2]:
				st.add_vertex(v)
		else:
			for v in [v0, v1, v2, v0, v2, v3]:
				st.add_vertex(v)
