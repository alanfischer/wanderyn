extends Node3D
## Generates collision for child MeshInstance3D nodes at runtime.
##
## A regular grid mesh (e.g. terrain built from a heightmap by
## tools/terrain_to_gltf.py) becomes a HeightMapShape3D — no triangles, no BVH,
## just the height array — which is far cheaper to build and query than a baked
## trimesh. Any other mesh falls back to Godot's create_trimesh_collision().

@export var collision_layer_value: int = 1  # Layer 1 = terrain, Layer 4 = buildings

func _ready() -> void:
	# Wait one frame for scene to be fully ready
	await get_tree().process_frame
	_generate_collision()


func _generate_collision() -> void:
	var meshes := _find_meshes(self)

	for mesh_instance in meshes:
		if mesh_instance.mesh == null:
			continue

		# Prefer a heightmap for regular grid meshes; otherwise bake a trimesh.
		if not _try_heightmap_collision(mesh_instance):
			mesh_instance.create_trimesh_collision()

		# Configure the created StaticBody3D
		for child in mesh_instance.get_children():
			if child is StaticBody3D:
				child.collision_layer = collision_layer_value
				child.collision_mask = 1
				break


## Builds a HeightMapShape3D under `mesh_instance` if its mesh is a regular XZ
## grid (one height per cell). Returns false if the mesh isn't grid-shaped, so
## the caller can fall back to a trimesh. The HeightMapShape3D uses unit spacing,
## so the cell size is carried as the CollisionShape3D's local X/Z scale; the
## node's own world transform (rotation/scale/offset) applies as usual.
func _try_heightmap_collision(mesh_instance: MeshInstance3D) -> bool:
	var arrays := mesh_instance.mesh.surface_get_arrays(0)
	var verts: PackedVector3Array = arrays[Mesh.ARRAY_VERTEX]
	var n := verts.size()
	if n < 4:
		return false

	# A regular grid has (distinct X count) × (distinct Z count) == vertex count.
	var xs := {}
	var zs := {}
	var min_x := INF
	var max_x := -INF
	var min_z := INF
	var max_z := -INF
	for v in verts:
		xs[snappedf(v.x, 0.001)] = true
		zs[snappedf(v.z, 0.001)] = true
		min_x = minf(min_x, v.x)
		max_x = maxf(max_x, v.x)
		min_z = minf(min_z, v.z)
		max_z = maxf(max_z, v.z)
	var width := xs.size()
	var depth := zs.size()
	if width < 2 or depth < 2 or width * depth != n:
		return false  # not a regular grid

	var sx := (max_x - min_x) / float(width - 1)
	var sz := (max_z - min_z) / float(depth - 1)
	if sx <= 0.0 or sz <= 0.0:
		return false

	# Bin each vertex to its (ix, iz) cell; row-major [iz * width + ix], matching
	# HeightMapShape3D.map_data. Heights are the mesh-local Y (world scale/offset
	# come from the node transform).
	var data := PackedFloat32Array()
	data.resize(width * depth)
	for v in verts:
		var ix := int(round((v.x - min_x) / sx))
		var iz := int(round((v.z - min_z) / sz))
		data[iz * width + ix] = v.y

	var shape := HeightMapShape3D.new()
	shape.map_width = width
	shape.map_depth = depth
	shape.map_data = data

	var body := StaticBody3D.new()
	var col := CollisionShape3D.new()
	col.shape = shape
	# HeightMapShape3D has unit X/Z spacing; scale it up to the mesh cell size.
	col.scale = Vector3(sx, 1.0, sz)
	body.add_child(col)
	mesh_instance.add_child(body)
	return true


func _find_meshes(node: Node) -> Array[MeshInstance3D]:
	var result: Array[MeshInstance3D] = []

	if node is MeshInstance3D:
		result.append(node)

	for child in node.get_children():
		result.append_array(_find_meshes(child))

	return result
