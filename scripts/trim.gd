class_name Trim
extends RefCounted
## Capstones on the masonry walls' tops, on the desktop (Surfaces.enabled): a course of the wall's
## own stone laid along the top of each free-standing wall (one whose top is a narrow strip between
## two outside corners, GoldSrcEdges), standing a little proud of both faces, so the walls end in a
## coping instead of a knife-cut edge. Visual only: the walls still collide where the map has them.

## How far the coping stands out from each face and above the top, and how deep it reaches down
## the faces (metres).
const OVERHANG := 0.05
const RISE := 0.06
const DROP := 0.14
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
	var tools := {}  # texture -> SurfaceTool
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
		if not tools.has(tex):
			var st := SurfaceTool.new()
			st.begin(Mesh.PRIMITIVE_TRIANGLES)
			st.set_smooth_group(-1)
			tools[tex] = st
		_course(tools[tex], a[i], b[i], inward[i], width * 0.5)
		laid += 1
	var node := Node3D.new()
	node.name = "Trim"
	parent.add_child(node)
	for tex: String in tools:
		var st: SurfaceTool = tools[tex]
		st.generate_normals()
		var mi := MeshInstance3D.new()
		mi.mesh = st.commit()
		var mat := Rubble._material(tex, textures[tex])
		mat.vertex_color_use_as_albedo = false  # the rubble's per-stone tone; the coping has none
		mi.material_override = mat
		node.add_child(mi)
	print("Trim: coping on %d wall tops in %d ms" % [laid, Time.get_ticks_msec() - t])
	return node


## One side's half of the coping along a top edge from p to q: a box from the wall's middle line
## (`half` in from the edge) out past the face, from below the top to above it, carried on past
## both ends so the corners close.
static func _course(st: SurfaceTool, p: Vector3, q: Vector3, into: Vector3, half: float) -> void:
	var dir := (q - p).normalized()
	var p0 := p - dir * OVERHANG
	var q0 := q + dir * OVERHANG
	var inner := into * half
	var outer := -into * OVERHANG
	var up := Vector3.UP * RISE
	var down := Vector3.DOWN * DROP
	var c := [
		p0 + outer + down, q0 + outer + down, q0 + inner + down, p0 + inner + down,
		p0 + outer + up, q0 + outer + up, q0 + inner + up, p0 + inner + up,
	]
	# The six faces, each wound so its front faces out.
	var faces := [[4, 5, 6, 7], [3, 2, 1, 0], [0, 1, 5, 4], [2, 3, 7, 6], [3, 0, 4, 7], [1, 2, 6, 5]]
	for f in faces:
		var v0: Vector3 = c[f[0]]
		var v1: Vector3 = c[f[1]]
		var v2: Vector3 = c[f[2]]
		var v3: Vector3 = c[f[3]]
		# Godot's front faces wind clockwise seen from outside.
		var n := (v1 - v0).cross(v2 - v0)
		var centre: Vector3 = (c[0] + c[6]) * 0.5
		if n.dot((v0 + v2) * 0.5 - centre) > 0.0:
			for v in [v0, v2, v1, v0, v3, v2]:
				st.add_vertex(v)
		else:
			for v in [v0, v1, v2, v0, v2, v3]:
				st.add_vertex(v)
