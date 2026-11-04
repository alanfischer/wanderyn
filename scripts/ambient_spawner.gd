extends Node3D
## Ambient Spawner
##
## Spawns ambient creatures (frogs, grass) around the player.
## Props are repositioned when player moves away from them.

const OvercastMaterials = preload("res://addons/overcast/overcast_materials.gd")

@export_group("Spawning")
@export var populate_distance: float = 30.0  # Distance from player to spawn props
@export var fade_start_distance: float = 20.0  # Start fading at this distance
@export var num_frogs: int = 12
@export var num_grass: int = 96

@export_group("Models")
@export var frog_model_path: String = "res://assets/models/Frog/frog.glb"
@export var grass_model_path: String = "res://assets/models/Grass/grass1.glb"

var player: Node3D = null
var props: Array = []

# Collision mask for terrain raycast
const TERRAIN_LAYER = 1


func _ready() -> void:
	# Wait a frame for scene to be ready
	await get_tree().process_frame

	player = get_tree().get_first_node_in_group("player")
	if player == null:
		push_warning("AmbientSpawner: No player found")
		return

	_spawn_initial_props()


func _process(_delta: float) -> void:
	if player == null:
		return

	_update_props()


func _spawn_initial_props() -> void:
	# Spawn frogs
	for i in range(num_frogs):
		var prop = _create_frog()
		if prop:
			_place_prop(prop, true)  # Random distance for initial spawn
			props.append(prop)

	# Spawn grass
	for i in range(num_grass):
		var prop = _create_static_prop(grass_model_path, 0.025)
		if prop:
			_place_prop(prop, true)  # Random distance for initial spawn
			props.append(prop)


func _create_frog() -> Node3D:
	var model_scene = load(frog_model_path) as PackedScene
	if model_scene == null:
		push_warning("Could not load frog model")
		return null

	# Create Frog creature
	var frog = Frog.new()
	frog.name = "Frog_%d" % props.size()

	# Add model as child BEFORE adding to tree so _ready finds it
	var model = model_scene.instantiate()
	model.scale = Vector3(0.025, 0.025, 0.025)
	model.rotation.x = deg_to_rad(-90)
	frog.add_child(model)

	add_child(frog)

	return frog


func _create_static_prop(model_path: String, prop_scale: float) -> Node3D:
	var model_scene = load(model_path) as PackedScene
	if model_scene == null:
		push_warning("Could not load prop model: " + model_path)
		return null

	var prop = model_scene.instantiate()
	prop.scale = Vector3(prop_scale, prop_scale, prop_scale)
	prop.rotation.x = deg_to_rad(-90)
	add_child(prop)

	return prop


func _place_prop(prop: Node3D, random_distance: bool = false) -> void:
	if player == null:
		return

	# Random angle around player
	var angle = randf() * TAU
	# Initial spawn: spread throughout circle. Respawn: at edge so player doesn't see pop-in
	var dist = populate_distance
	if random_distance:
		dist = randf_range(3.0, populate_distance)
	var offset = Vector3(sin(angle) * dist, 0, cos(angle) * dist)
	var start_pos = player.global_position + offset + Vector3(0, 50, 0)
	var end_pos = start_pos - Vector3(0, 100, 0)

	# Raycast to find terrain
	var space_state = get_world_3d().direct_space_state
	var query = PhysicsRayQueryParameters3D.create(start_pos, end_pos, TERRAIN_LAYER)
	var result = space_state.intersect_ray(query)

	if result:
		# Only spawn on terrain/ground, not buildings
		var collider = result.collider
		var is_ground = _is_ground(collider)

		if is_ground:
			prop.global_position = result.position
			prop.rotation.y = randf() * TAU
			prop.visible = true
		else:
			# Not ground, hide prop
			prop.visible = false
			prop.global_position = player.global_position + offset
	else:
		# No terrain found, hide prop
		prop.visible = false
		prop.global_position = player.global_position + offset


func _update_props() -> void:
	for prop in props:
		if prop == null:
			continue

		var dist = player.global_position.distance_to(prop.global_position)

		# Reposition if too far
		if dist > populate_distance * 1.5:
			_place_prop(prop)
			dist = player.global_position.distance_to(prop.global_position)

		# Fade based on distance (only for static props, not creatures)
		if prop is Creature:
			continue

		var alpha = 1.0
		if dist > fade_start_distance:
			alpha = 1.0 - (dist - fade_start_distance) / (populate_distance - fade_start_distance)
			alpha = clamp(alpha, 0.0, 1.0)

		_set_prop_alpha(prop, alpha)


func _set_prop_alpha(prop: Node3D, alpha: float) -> void:
	# Find all mesh instances and set their transparency
	var meshes = _find_mesh_instances(prop)
	for mesh in meshes:
		if mesh.material_override:
			_set_alpha(mesh.material_override, alpha)
		else:
			# A transparent copy per surface, made once; Overcast's twin of it when the sky converts
			for i in range(mesh.get_surface_override_material_count()):
				var mat = mesh.get_surface_override_material(i)
				if mat == null or not mat.has_meta("faded"):
					var src = OvercastMaterials.source_of(mesh.get_active_material(i))
					if not src is BaseMaterial3D:
						continue
					var faded: BaseMaterial3D = src.duplicate()
					faded.transparency = BaseMaterial3D.TRANSPARENCY_ALPHA_DEPTH_PRE_PASS
					mat = OvercastMaterials.convert_material(faded) if mat is ShaderMaterial else faded
					mat.set_meta("faded", true)
					mesh.set_surface_override_material(i, mat)
				_set_alpha(mat, alpha)


func _set_alpha(mat: Material, alpha: float) -> void:
	if mat is ShaderMaterial:
		var color: Color = mat.get_shader_parameter("albedo")
		color.a = alpha
		mat.set_shader_parameter("albedo", color)
	elif mat is BaseMaterial3D:
		mat.albedo_color.a = alpha


func _find_mesh_instances(node: Node) -> Array:
	var meshes = []
	if node is MeshInstance3D:
		meshes.append(node)
	for child in node.get_children():
		meshes.append_array(_find_mesh_instances(child))
	return meshes


func _is_ground(collider: Node) -> bool:
	if collider == null:
		return false

	# Check if in "ground" group
	if collider.is_in_group("ground"):
		return true

	# Check name contains terrain/ground
	var collider_name = collider.name.to_lower()
	if "terrain" in collider_name or "ground" in collider_name:
		return true

	# Check parent names (terrain might be nested)
	var parent = collider.get_parent()
	while parent:
		var parent_name = parent.name.to_lower()
		if "terrain" in parent_name or "ground" in parent_name:
			return true
		if parent.is_in_group("ground"):
			return true
		parent = parent.get_parent()

	return false
