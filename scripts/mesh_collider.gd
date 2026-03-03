extends Node3D
## Generates trimesh collision for all child MeshInstance3D nodes at runtime.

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

		# Use Godot's built-in collision generation
		mesh_instance.create_trimesh_collision()

		# Configure the created StaticBody3D
		for child in mesh_instance.get_children():
			if child is StaticBody3D:
				child.collision_layer = collision_layer_value
				child.collision_mask = 1
				break


func _find_meshes(node: Node) -> Array[MeshInstance3D]:
	var result: Array[MeshInstance3D] = []

	if node is MeshInstance3D:
		result.append(node)

	for child in node.get_children():
		result.append_array(_find_meshes(child))

	return result
