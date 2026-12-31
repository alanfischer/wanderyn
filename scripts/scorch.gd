extends MeshInstance3D
## The charring under a big fire (scripts/flame.gd): a copy of the level's own triangles about it, the
## map's logs and floors and the ground, drawn over them with shaders/scorch.gdshader.

const SHADER := preload("res://shaders/scorch.gdshader")
## Seen from no further, metres: past this the ground's coarser levels of detail part from the copy.
const SEEN_TO := 40.0


## Over whatever stands within radius metres of this node's place, in the level given.
func lay(level: Node, radius: float, noise: Texture2D) -> void:
	var box := AABB(global_position - Vector3.ONE * radius, Vector3.ONE * radius * 2.0)
	var inward := global_transform.affine_inverse()
	var verts := PackedVector3Array()
	var normals := PackedVector3Array()
	for mi: MeshInstance3D in level.find_children("*", "MeshInstance3D", true, false):
		if mi.mesh == null or not mi.is_visible_in_tree() or not _is_level(mi):
			continue
		var out := mi.global_transform
		if not (out * mi.get_aabb()).intersects(box):
			continue
		var near := out.affine_inverse() * box
		var faces := mi.mesh.get_faces()
		for i in range(0, faces.size(), 3):
			var a := faces[i]
			var b := faces[i + 1]
			var c := faces[i + 2]
			var low := a.min(b).min(c)
			var high := a.max(b).max(c)
			if low.x > near.end.x or low.y > near.end.y or low.z > near.end.z \
					or high.x < near.position.x or high.y < near.position.y or high.z < near.position.z:
				continue
			a = inward * (out * a)
			b = inward * (out * b)
			c = inward * (out * c)
			var normal := (c - a).cross(b - a).normalized()  # Godot's fronts wind clockwise
			# What the fire stands on hides its own underside from it: a tower's floor is charred on top alone.
			if normal.y < -0.5 and maxf(a.y, maxf(b.y, c.y)) <= 0.0:
				continue
			verts.append_array([a, b, c])
			normals.append_array([normal, normal, normal])
	if verts.is_empty():
		return
	var arrays := []
	arrays.resize(Mesh.ARRAY_MAX)
	arrays[Mesh.ARRAY_VERTEX] = verts
	arrays[Mesh.ARRAY_NORMAL] = normals
	var copy := ArrayMesh.new()
	copy.add_surface_from_arrays(Mesh.PRIMITIVE_TRIANGLES, arrays)
	mesh = copy
	var mat := ShaderMaterial.new()
	mat.shader = SHADER
	mat.render_priority = -1  # under the flame
	mat.set_shader_parameter(&"noise", noise)
	mat.set_shader_parameter(&"radius", radius)
	material_override = mat
	cast_shadow = GeometryInstance3D.SHADOW_CASTING_SETTING_OFF
	visibility_range_end = SEEN_TO


## The map (goldsrc-godot draws it on layer 2) or the terrain, not what moves about on them.
static func _is_level(mi: MeshInstance3D) -> bool:
	return mi.layers & 2 or mi.name.begins_with("Tile_")
