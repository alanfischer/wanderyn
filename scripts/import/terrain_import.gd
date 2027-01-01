@tool
extends EditorScenePostImport
## The terrain, finished at import: finer, matte, with its detail layer and its collision built in.
##
## Finer: the source heightmap is 128x128 (1.6 m between points, 8-bit heights), so the ground
## came out in facets and terraces. The grid is made REFINE times finer here, by Catmull-Rom
## through every source point, with RELIEF of bumps on top. Here and not in the converter, so the
## repository keeps the small mesh. The curve is kept between the two points it joins: beside a
## sheer drop (the cellar's pit by the cathedral, the cliffs) Catmull-Rom would raise a lip above
## the ground and sink a trough below it.
##
## Holes cut close: the cellar's pit falls away between one source point and the next, 1.6 m that
## came out as a trench before the cellar's door, wider than the walls that should hide it. The
## ground round a hole goes on level over its rim, and drops within a fine cell inside it.
##
## Matte: glTF has no specular, and Godot's default gives the ground a sheen of sun and pale sky
## that washes it out at the shallow angles it is seen at. The original drew it lit, no shine.
##
## Detail: the original drew detail.bmp over the terrain as a layer of its own, tiled finely. glTF
## has none, so tools/terrain_to_gltf.py writes it beside the GLB, with a normal map of its grain,
## and they go on here, over UV2.
##
## In tiles, each with its own levels of detail: the whole island as one mesh would always be drawn
## whole and in full, as the camera stands on it. Tiled, a tile out of view (or out of a shadow
## cascade) is not drawn, and a far tile draws one of the coarser meshes Godot's simplifier makes
## of it (ImporterMesh.generate_lods, as for imported models). The simplifier keeps each tile's
## edges as they are, so neighbours at different detail still meet. The tiles go under a Node3D
## that takes the mesh's place, name and transform.
##
## Collision: the terrain is a regular grid (tools/terrain_to_gltf.py), so a HeightMapShape3D —
## just the height array, no triangles — rather than a trimesh. Hop collides with it.
##
## Square: the source mesh lies half a turn about y from the island. The turn is made here, on the
## grid, so the island's scene places the terrain unturned, and its HeightMapShape3D stands square
## to the world. Hop traces a box over a square heightmap as a point over a grown grid, which is
## far cheaper than its triangles. The GBA's ground grid (extern/lite-godot/tools/ground.py) is square to its
## map the same way.

## Times the detail tiles across the terrain, each way.
const DETAIL_REPEAT := 64.0
const REFINE := 4
## Height of the bumps, in the mesh's units (the island's scene stretches heights 3.8 times, so
## about 10 cm there), and their size.
const RELIEF := 0.025
const RELIEF_WAVELENGTH := 3.2
## A fall of more than this from one source point to the next, in the mesh's units (3.8 m on the island,
## whose steepest slope falls 1 m), is the side of a hole.
const SHEER := 1.0
## Cells along a tile's side.
const TILE_CELLS := 64
## How much the island's scene stretches heights (its Terrain node's Y scale). The simplifier
## measures its error in the mesh's own units, where hills are this much flatter than they stand,
## so it is shown them stretched: it would otherwise flatten them too soon.
const LOD_HEIGHT_SCALE := 3.8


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
		grid = _turned(_refined(grid))
		if mi == scene:
			push_error("terrain_import: the terrain mesh is the scene's root; left as one mesh")
			continue
		var tiles := _tiled(mi, scene)
		var w: int = grid["width"]
		var d: int = grid["depth"]
		var count := 0
		for z0 in range(0, d - 1, TILE_CELLS):
			for x0 in range(0, w - 1, TILE_CELLS):
				var tile := MeshInstance3D.new()
				tile.name = "Tile_%d_%d" % [x0 / TILE_CELLS, z0 / TILE_CELLS]
				tile.mesh = _tile_mesh(grid, mat, x0, z0, mini(x0 + TILE_CELLS, w - 1), mini(z0 + TILE_CELLS, d - 1))
				tiles.add_child(tile)
				tile.owner = scene
				count += 1
		_add_heightmap_collision(tiles, grid, scene)
		print("terrain_import: %dx%d grid in %d tiles" % [w, d, count])
	return scene


## A Node3D in `mi`'s place, with its name, transform and children, to hold the tiles; `mi` is freed.
func _tiled(mi: MeshInstance3D, scene: Node) -> Node3D:
	var tiles := Node3D.new()
	var parent := mi.get_parent()
	var node_name := mi.name
	tiles.transform = mi.transform
	parent.add_child(tiles)
	parent.move_child(tiles, mi.get_index())
	tiles.owner = scene
	for child in mi.get_children():
		child.reparent(tiles, false)
	parent.remove_child(mi)
	mi.free()
	tiles.name = node_name
	return tiles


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
## RELIEF of smooth noise; and the holes cut in that.
func _refined(grid: Dictionary) -> Dictionary:
	var w: int = grid["width"]
	var d: int = grid["depth"]
	var source: PackedFloat32Array = grid["heights"]
	var holes := _holes(source, w, d)
	var h := _filled(source, holes, w, d)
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
	# Every fine point of a cell whose four corners are in a hole, but for those on the hole's rim.
	for z in range(1, d2 - 1):
		for x in range(1, w2 - 1):
			var x0 := (x - 1) / REFINE
			var z0 := (z - 1) / REFINE
			var x1 := x / REFINE
			var z1 := z / REFINE
			if holes[z0 * w + x0] and holes[z0 * w + x1 + 1] and holes[(z1 + 1) * w + x0] and holes[(z1 + 1) * w + x1 + 1]:
				out[z * w2 + x] = source[z1 * w + x1]
	var refined := grid.duplicate()
	refined["width"] = w2
	refined["depth"] = d2
	refined["cell"] = cell
	refined["heights"] = out
	return refined


## Which source points are in a hole: 1 for each that a sheer fall leads down to, and for those level with it
## beside it.
func _holes(h: PackedFloat32Array, w: int, d: int) -> PackedByteArray:
	var holes := PackedByteArray()
	holes.resize(w * d)
	var found := PackedInt32Array()
	for i in w * d:
		for n in _beside(i, w, d):
			if h[n] - h[i] > SHEER:
				holes[i] = 1
				found.append(i)
				break
	var next := 0
	while next < found.size():
		var i := found[next]
		next += 1
		for n in _beside(i, w, d):
			if not holes[n] and absf(h[n] - h[i]) < SHEER:
				holes[n] = 1
				found.append(n)
	return holes


## The heights with the holes filled, from their rims in, each point as high as those round it.
func _filled(h: PackedFloat32Array, holes: PackedByteArray, w: int, d: int) -> PackedFloat32Array:
	var out := h.duplicate()
	var left := holes.duplicate()
	while left.has(1):
		var before := left.duplicate()
		for i in w * d:
			if not before[i]:
				continue
			var sum := 0.0
			var count := 0
			for n in _beside(i, w, d):
				if not before[n]:
					sum += out[n]
					count += 1
			if count > 0:
				out[i] = sum / count
				left[i] = 0
		if left == before:
			break  # all of it is hole
	return out


static func _beside(i: int, w: int, d: int) -> PackedInt32Array:
	var beside := PackedInt32Array()
	if i % w > 0:
		beside.append(i - 1)
	if i % w < w - 1:
		beside.append(i + 1)
	if i >= w:
		beside.append(i - w)
	if i < w * (d - 1):
		beside.append(i + w)
	return beside


## Half a turn about y: each height to the opposite corner, the corners' places and UVs swapped.
## After _refined, so its relief, sampled where the source lies, stays where it was. A cell's
## diagonal and the way its triangles wind come through a half turn as they were.
func _turned(grid: Dictionary) -> Dictionary:
	var w: int = grid["width"]
	var d: int = grid["depth"]
	var cell: Vector2 = grid["cell"]
	var lo: Vector2 = grid["lo"]
	var heights: PackedFloat32Array = (grid["heights"] as PackedFloat32Array).duplicate()
	heights.reverse()  # row-major, so both axes at once
	var turned := grid.duplicate()
	turned["heights"] = heights
	turned["lo"] = -(lo + Vector2(w - 1, d - 1) * cell)
	turned["uv_lo"] = grid["uv_hi"]
	turned["uv_hi"] = grid["uv_lo"]
	return turned


## Catmull-Rom from p1 to p2, held between them, so it neither overshoots nor undershoots.
static func _catmull_rom(p0: float, p1: float, p2: float, p3: float, t: float) -> float:
	var v := p1 + 0.5 * t * (p2 - p0 + t * (2.0 * p0 - 5.0 * p1 + 4.0 * p2 - p3 + t * (3.0 * (p1 - p2) + p3 - p0)))
	return clampf(v, minf(p1, p2), maxf(p1, p2))


## The grid's cells from (x0, z0) to (x1, z1), with its levels of detail. Normals and UVs come from
## the whole grid, so tiles meet without a seam.
func _tile_mesh(grid: Dictionary, material: Material, x0: int, z0: int, x1: int, z1: int) -> ArrayMesh:
	var w: int = grid["width"]
	var d: int = grid["depth"]
	var h: PackedFloat32Array = grid["heights"]
	var cell: Vector2 = grid["cell"]
	var lo: Vector2 = grid["lo"]
	var uv_lo: Vector2 = grid["uv_lo"]
	var uv_hi: Vector2 = grid["uv_hi"]
	var tw := x1 - x0 + 1
	var td := z1 - z0 + 1
	var verts := PackedVector3Array()
	var normals := PackedVector3Array()
	var uvs := PackedVector2Array()
	verts.resize(tw * td)
	normals.resize(tw * td)
	uvs.resize(tw * td)
	for z in range(z0, z1 + 1):
		for x in range(x0, x1 + 1):
			var i := (z - z0) * tw + (x - x0)
			var g := z * w + x
			verts[i] = Vector3(lo.x + x * cell.x, h[g], lo.y + z * cell.y)
			var dx := h[z * w + mini(x + 1, w - 1)] - h[z * w + maxi(x - 1, 0)]
			var dz := h[mini(z + 1, d - 1) * w + x] - h[maxi(z - 1, 0) * w + x]
			normals[i] = Vector3(-dx / (2.0 * cell.x), 1.0, -dz / (2.0 * cell.y)).normalized()
			uvs[i] = uv_lo + (uv_hi - uv_lo) * Vector2(float(x) / (w - 1), float(z) / (d - 1))
	var indices := PackedInt32Array()
	indices.resize((tw - 1) * (td - 1) * 6)
	var k := 0
	var down: bool = grid["winds_down"]
	for z in td - 1:
		for x in tw - 1:
			var i00 := z * tw + x
			var i10 := i00 + 1
			var i01 := i00 + tw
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
	st.generate_tangents()  # keeps the vertices in order, so the levels' indices fit them
	arrays = st.commit_to_arrays()

	# The levels, from the tile with its heights as the scene stands them.
	var stretched := arrays.duplicate()
	var tall := (arrays[Mesh.ARRAY_VERTEX] as PackedVector3Array).duplicate()
	for i in tall.size():
		var v := tall[i]
		v.y *= LOD_HEIGHT_SCALE
		tall[i] = v
	stretched[Mesh.ARRAY_VERTEX] = tall
	var simplify := ImporterMesh.new()
	simplify.add_surface(Mesh.PRIMITIVE_TRIANGLES, stretched)
	simplify.generate_lods(60.0, 25.0, [])
	var lods := {}
	for i in simplify.get_surface_lod_count(0):
		lods[simplify.get_surface_lod_size(0, i)] = simplify.get_surface_lod_indices(0, i)

	var mesh := ArrayMesh.new()
	mesh.add_surface_from_arrays(Mesh.PRIMITIVE_TRIANGLES, arrays, [], lods)
	mesh.surface_set_material(0, material)
	return mesh


## A StaticBody3D with the grid's heights under `mi` (the tiles' node). HeightMapShape3D has unit
## spacing, so the cell size is the CollisionShape3D's X/Z scale; the node's own transform applies
## as usual.
func _add_heightmap_collision(mi: Node3D, grid: Dictionary, owner_root: Node) -> void:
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
	# Where the grid's corners fall on the colour map, for scripts/terrain_field.gd.
	col.set_meta("uv_lo", grid["uv_lo"])
	col.set_meta("uv_hi", grid["uv_hi"])
	mi.add_child(body)
	body.add_child(col)
	body.owner = owner_root
	col.owner = owner_root
