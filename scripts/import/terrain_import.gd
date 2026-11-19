@tool
extends EditorScenePostImport
## The terrain, finished at import: finer, matte, with its detail layer and its collision built in.
##
## Finer: the source heightmap is 128x128 (1.6 m between points, 8-bit heights), so the ground
## came out in facets and terraces. The grid is made REFINE times finer here, by Catmull-Rom
## through every source point, with RELIEF of bumps on top. Here and not in the converter, so the
## repository keeps the small mesh.
##
## Matte: glTF has no specular, and Godot's default gives the ground a sheen of sun and pale sky
## that washes it out at the shallow angles it is seen at. The original drew it lit, no shine.
##
## Detail: the original drew detail.bmp over the terrain as a layer of its own, tiled finely. glTF
## has none, so tools/terrain_to_gltf.py writes it beside the GLB, with a normal map of its grain,
## and they go on here, over UV2.
##
## Collision: the terrain is a regular grid (tools/terrain_to_gltf.py), so a HeightMapShape3D —
## just the height array, no triangles — rather than a trimesh. Hop collides with it.

## Times the detail tiles across the terrain, each way.
const DETAIL_REPEAT := 64.0
const REFINE := 4
## Height of the bumps, in the mesh's units (the island's scene stretches heights 3.8 times, so
## about 10 cm there), and their size.
const RELIEF := 0.025
const RELIEF_WAVELENGTH := 3.2


func _post_import(scene: Node) -> Object:
	var base := get_source_file().get_basename()
	var detail := _load(base + "_detail.png")
	var detail_normal := _load(base + "_detail_normal.png")
	for mi in scene.find_children("*", "MeshInstance3D", true, false):
		var grid := _grid_of(mi.mesh)
		if grid.is_empty():
			push_error("terrain_import: %s is not a regular grid" % mi.name)
			continue
		var mat := mi.mesh.surface_get_material(0) as BaseMaterial3D
		if mat:
			mat.metallic_specular = 0.0
			if detail:
				mat.detail_enabled = true
				mat.detail_albedo = detail
				mat.detail_normal = detail_normal
				mat.detail_blend_mode = BaseMaterial3D.BLEND_MODE_MUL
				mat.detail_uv_layer = BaseMaterial3D.DETAIL_UV_2
				mat.uv2_scale = Vector3(DETAIL_REPEAT, DETAIL_REPEAT, 1.0)
		grid = _refined(grid)
		mi.mesh = _mesh_of(grid, mat)
		_add_heightmap_collision(mi, grid, scene)
	return scene


func _load(path: String) -> Texture2D:
	return load(path) if ResourceLoader.exists(path) else null


## The mesh's grid: its size, corner, spacing, heights row-major [iz * width + ix], the UVs at its
## two far corners (UV runs linearly along it), and the way its triangles wind.
func _grid_of(mesh: Mesh) -> Dictionary:
	var arrays := mesh.surface_get_arrays(0)
	var verts: PackedVector3Array = arrays[Mesh.ARRAY_VERTEX]
	var uvs: PackedVector2Array = arrays[Mesh.ARRAY_TEX_UV]
	var indices: PackedInt32Array = arrays[Mesh.ARRAY_INDEX]
	var xs := {}
	var zs := {}
	var lo := Vector2(INF, INF)
	var hi := Vector2(-INF, -INF)
	for v in verts:
		xs[snappedf(v.x, 0.001)] = true
		zs[snappedf(v.z, 0.001)] = true
		lo = lo.min(Vector2(v.x, v.z))
		hi = hi.max(Vector2(v.x, v.z))
	var width := xs.size()
	var depth := zs.size()
	if width < 2 or depth < 2 or width * depth != verts.size() or indices.size() < 3:
		return {}
	var cell := Vector2((hi.x - lo.x) / (width - 1), (hi.y - lo.y) / (depth - 1))
	var heights := PackedFloat32Array()
	heights.resize(width * depth)
	var uv_lo := Vector2.ZERO
	var uv_hi := Vector2.ONE
	for i in verts.size():
		var v := verts[i]
		var ix := roundi((v.x - lo.x) / cell.x)
		var iz := roundi((v.z - lo.y) / cell.y)
		heights[iz * width + ix] = v.y
		if ix == 0 and iz == 0:
			uv_lo = uvs[i]
		elif ix == width - 1 and iz == depth - 1:
			uv_hi = uvs[i]
	var a := verts[indices[0]]
	var turn := (verts[indices[1]] - a).cross(verts[indices[2]] - a).y
	return {"width": width, "depth": depth, "lo": lo, "cell": cell, "heights": heights,
		"uv_lo": uv_lo, "uv_hi": uv_hi, "winds_down": turn < 0.0}


## REFINE times finer: Catmull-Rom through the source's points, row by row and then down, plus
## RELIEF of smooth noise.
func _refined(grid: Dictionary) -> Dictionary:
	var w: int = grid["width"]
	var d: int = grid["depth"]
	var h: PackedFloat32Array = grid["heights"]
	var w2 := (w - 1) * REFINE + 1
	var d2 := (d - 1) * REFINE + 1
	var rows: Array[PackedFloat32Array] = []
	for iz in d:
		var row := PackedFloat32Array()
		row.resize(w2)
		var o := iz * w
		for x in w2:
			var i := mini(x / REFINE, w - 2)
			var t := float(x - i * REFINE) / REFINE
			row[x] = _catmull_rom(h[o + maxi(i - 1, 0)], h[o + i], h[o + i + 1], h[o + mini(i + 2, w - 1)], t)
		rows.append(row)
	var cell: Vector2 = grid["cell"] / REFINE
	var lo: Vector2 = grid["lo"]
	var noise := FastNoiseLite.new()
	noise.noise_type = FastNoiseLite.TYPE_SIMPLEX_SMOOTH
	noise.seed = 7
	noise.frequency = 1.0 / RELIEF_WAVELENGTH
	noise.fractal_octaves = 3
	var out := PackedFloat32Array()
	out.resize(w2 * d2)
	for z in d2:
		var j := mini(z / REFINE, d - 2)
		var t := float(z - j * REFINE) / REFINE
		var r0 := rows[maxi(j - 1, 0)]
		var r1 := rows[j]
		var r2 := rows[j + 1]
		var r3 := rows[mini(j + 2, d - 1)]
		for x in w2:
			var bump := noise.get_noise_2d(lo.x + x * cell.x, lo.y + z * cell.y) * RELIEF
			out[z * w2 + x] = _catmull_rom(r0[x], r1[x], r2[x], r3[x], t) + bump
	var refined := grid.duplicate()
	refined["width"] = w2
	refined["depth"] = d2
	refined["cell"] = cell
	refined["heights"] = out
	return refined


static func _catmull_rom(p0: float, p1: float, p2: float, p3: float, t: float) -> float:
	return p1 + 0.5 * t * (p2 - p0 + t * (2.0 * p0 - 5.0 * p1 + 4.0 * p2 - p3 + t * (3.0 * (p1 - p2) + p3 - p0)))


func _mesh_of(grid: Dictionary, material: Material) -> ArrayMesh:
	var w: int = grid["width"]
	var d: int = grid["depth"]
	var h: PackedFloat32Array = grid["heights"]
	var cell: Vector2 = grid["cell"]
	var lo: Vector2 = grid["lo"]
	var uv_lo: Vector2 = grid["uv_lo"]
	var uv_hi: Vector2 = grid["uv_hi"]
	var verts := PackedVector3Array()
	var normals := PackedVector3Array()
	var uvs := PackedVector2Array()
	verts.resize(w * d)
	normals.resize(w * d)
	uvs.resize(w * d)
	for z in d:
		for x in w:
			var i := z * w + x
			verts[i] = Vector3(lo.x + x * cell.x, h[i], lo.y + z * cell.y)
			var dx := h[z * w + mini(x + 1, w - 1)] - h[z * w + maxi(x - 1, 0)]
			var dz := h[mini(z + 1, d - 1) * w + x] - h[maxi(z - 1, 0) * w + x]
			normals[i] = Vector3(-dx / (2.0 * cell.x), 1.0, -dz / (2.0 * cell.y)).normalized()
			uvs[i] = uv_lo + (uv_hi - uv_lo) * Vector2(float(x) / (w - 1), float(z) / (d - 1))
	var indices := PackedInt32Array()
	indices.resize((w - 1) * (d - 1) * 6)
	var k := 0
	var down: bool = grid["winds_down"]
	for z in d - 1:
		for x in w - 1:
			var i00 := z * w + x
			var i10 := i00 + 1
			var i01 := i00 + w
			var i11 := i01 + 1
			# (i00, i10, i01) turns downward; the source's winding decides which way round.
			var tris := [i00, i10, i01, i10, i11, i01] if down else [i00, i01, i10, i10, i01, i11]
			for v in tris:
				indices[k] = v
				k += 1
	var arrays := []
	arrays.resize(Mesh.ARRAY_MAX)
	arrays[Mesh.ARRAY_VERTEX] = verts
	arrays[Mesh.ARRAY_NORMAL] = normals
	arrays[Mesh.ARRAY_TEX_UV] = uvs
	arrays[Mesh.ARRAY_TEX_UV2] = uvs
	arrays[Mesh.ARRAY_INDEX] = indices
	var st := SurfaceTool.new()
	st.create_from_arrays(arrays)
	st.generate_tangents()
	var mesh := st.commit()
	mesh.surface_set_material(0, material)
	return mesh


## A StaticBody3D with the grid's heights under `mi`. HeightMapShape3D has unit spacing, so the
## cell size is the CollisionShape3D's X/Z scale; the mesh node's own transform applies as usual.
func _add_heightmap_collision(mi: MeshInstance3D, grid: Dictionary, owner_root: Node) -> void:
	var shape := HeightMapShape3D.new()
	shape.map_width = grid["width"]
	shape.map_depth = grid["depth"]
	shape.map_data = grid["heights"]
	var cell: Vector2 = grid["cell"]
	var lo: Vector2 = grid["lo"]
	var body := StaticBody3D.new()
	body.name = "Collision"
	var col := CollisionShape3D.new()
	col.name = "Shape"
	col.shape = shape
	col.scale = Vector3(cell.x, 1.0, cell.y)
	# The shape is centred on its node; the grid may not be centred on the mesh's origin.
	col.position = Vector3(lo.x + (shape.map_width - 1) * cell.x * 0.5, 0.0, lo.y + (shape.map_depth - 1) * cell.y * 0.5)
	mi.add_child(body)
	body.add_child(col)
	body.owner = owner_root
	col.owner = owner_root
