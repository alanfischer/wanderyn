@tool
extends EditorScenePostImport
## The terrain is ground, not a polished surface: glTF has no way to say so, and Godot's default
## specular gives it a sheen of sun and pale sky that washes it out at the shallow angles it is
## seen at. The original drew it lit with no shine.


func _post_import(scene: Node) -> Object:
	for mi in scene.find_children("*", "MeshInstance3D", true, false):
		var mesh: Mesh = mi.mesh
		for i in mesh.get_surface_count():
			var mat := mesh.surface_get_material(i) as BaseMaterial3D
			if mat:
				mat.metallic_specular = 0.0
	return scene
