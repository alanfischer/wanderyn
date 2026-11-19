@tool
extends EditorScenePostImport
## The terrain, finished at import: matte, and with its collision built in.
##
## Matte: glTF has no specular, and Godot's default gives the ground a sheen of sun and pale sky
## that washes it out at the shallow angles it is seen at. The original drew it lit, no shine.
##
## Detail: the original drew detail.bmp over the terrain as a layer of its own, tiled finely. glTF
## has none, so tools/terrain_to_gltf.py writes it beside the GLB and it goes on here, over UV2.
##
## Collision: the terrain is a regular grid (tools/terrain_to_gltf.py), so a HeightMapShape3D —
## just the height array, no triangles — rather than a trimesh. Hop collides with it.

## Times the detail tiles across the terrain, each way.
const DETAIL_REPEAT := 64.0


func _post_import(scene: Node) -> Object:
	var detail_path := get_source_file().get_basename() + "_detail.png"
	var detail: Texture2D = load(detail_path) if ResourceLoader.exists(detail_path) else null
	for mi in scene.find_children("*", "MeshInstance3D", true, false):
		var mesh: Mesh = mi.mesh
		for i in mesh.get_surface_count():
			var mat := mesh.surface_get_material(i) as BaseMaterial3D
			if mat:
				mat.metallic_specular = 0.0
				if detail:
					mat.detail_enabled = true
					mat.detail_albedo = detail
					mat.detail_blend_mode = BaseMaterial3D.BLEND_MODE_MUL
					mat.detail_uv_layer = BaseMaterial3D.DETAIL_UV_2
					mat.uv2_scale = Vector3(DETAIL_REPEAT, DETAIL_REPEAT, 1.0)
		_add_heightmap_collision(mi, scene)
	return scene


## A StaticBody3D with the grid's heights under `mi`. HeightMapShape3D has unit spacing, so the
## cell size is the CollisionShape3D's X/Z scale; the mesh node's own transform applies as usual.
func _add_heightmap_collision(mi: MeshInstance3D, owner_root: Node) -> void:
	var verts: PackedVector3Array = mi.mesh.surface_get_arrays(0)[Mesh.ARRAY_VERTEX]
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
	if width < 2 or depth < 2 or width * depth != verts.size():
		push_error("terrain_import: %s is not a regular grid" % mi.name)
		return
	var cell := Vector2((hi.x - lo.x) / (width - 1), (hi.y - lo.y) / (depth - 1))
	# Row-major [iz * width + ix], as HeightMapShape3D.map_data has it.
	var data := PackedFloat32Array()
	data.resize(width * depth)
	for v in verts:
		var ix := roundi((v.x - lo.x) / cell.x)
		var iz := roundi((v.z - lo.y) / cell.y)
		data[iz * width + ix] = v.y
	var shape := HeightMapShape3D.new()
	shape.map_width = width
	shape.map_depth = depth
	shape.map_data = data

	var body := StaticBody3D.new()
	body.name = "Collision"
	var col := CollisionShape3D.new()
	col.name = "Shape"
	col.shape = shape
	col.scale = Vector3(cell.x, 1.0, cell.y)
	mi.add_child(body)
	body.add_child(col)
	body.owner = owner_root
	col.owner = owner_root
