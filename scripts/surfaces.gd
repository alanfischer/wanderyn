class_name Surfaces
extends RefCounted
## Surface detail on the desktop (Quality.full_materials: Forward+, not a phone): each texture's
## relief, roughness and occlusion, made from the texture itself by tools/make_materials.py and kept
## in assets/materials/ as <texture>_normal.png and <texture>_orm.png. The maps' stone and wood then
## catch the live sun on their edges and fall into shade in their joints, marble and steel shine, and
## the rain smooths it all; the models' armour, leather and rock the same.
##
## The maps take them through their shader hook (shaders/goldsrc_hook.gdshaderinc), one material per
## texture; the models through their StandardMaterial3Ds, before OvercastMaterials converts them.
## Anything without maps, and every other build, draws as before.

const DIR := "res://assets/materials/"

## How strongly each kind of surface takes its relief, over what the maps hold.
const MAP_RELIEF := 1.6
const MODEL_RELIEF := 1.0
## Metres from a map texture's face down to its deepest joint, for parallax (the ORM map's alpha).
const MAP_PARALLAX := 0.025
## How far from a triangle the map's corners are looked for (GoldSrcEdges): as far as the longest
## of the hook's effects reaches, a wall top's rain streaks.
const EDGE_REACH := 1.8
# How far in the map's outside corners are rounded, in metres (4 GoldSrc units).
const BEVEL_WIDTH := 0.1

static var _sets := {}  # texture name -> [normal, orm], or [] where it has none


## The maps' and models' textures' surface detail, as far as this device draws it.
static func enabled() -> bool:
	return Quality.full_materials()


## The texture's maps, [normal, orm], or [] if it has none.
static func maps_for(texture_name: String) -> Array:
	if not _sets.has(texture_name):
		var normal := DIR + texture_name + "_normal.png"
		var orm := DIR + texture_name + "_orm.png"
		if ResourceLoader.exists(normal) and ResourceLoader.exists(orm):
			_sets[texture_name] = [load(normal), load(orm)]
		else:
			_sets[texture_name] = []
	return _sets[texture_name]


## The map's materials, by the texture each draws, and its corners (the map must be in the tree).
## `ground` is the level's terrain, if it has one, for the grime where walls stand in it.
static func apply_map(map_root: Node, ground: TerrainField = null) -> int:
	if not enabled():
		return 0
	var t := Time.get_ticks_msec()
	# The corners as the mapper made them, for the rubble and the stonework to follow: rounding
	# them turns each into a few shallow ones.
	var corners := GoldSrcEdges.find(map_root)
	var rounded := GoldSrcEdges.bevel(map_root, BEVEL_WIDTH)
	var annotated := GoldSrcEdges.annotate(map_root, EDGE_REACH)
	map_root.set_meta("goldsrc_edges", corners)
	var edge_ms := Time.get_ticks_msec() - t
	var ground_tex := _ground_texture(ground) if ground else null
	var count := 0
	var done := {}
	for mi: MeshInstance3D in map_root.find_children("*", "MeshInstance3D", true, false):
		if mi.mesh == null:
			continue
		for i in mi.mesh.get_surface_count():
			var mat := mi.get_active_material(i) as ShaderMaterial
			if mat == null or done.has(mat):
				continue
			done[mat] = true
			mat.set_shader_parameter("wanderyn_edges", 1.0)
			if _map_texture_name(mi, i) in Rubble.SHEDS:
				mat.set_shader_parameter("wanderyn_weathers", 1.0)
			if ground_tex:
				mat.set_shader_parameter("wanderyn_ground", ground_tex)
				mat.set_shader_parameter("wanderyn_ground_uv", _ground_uv(ground))
				mat.set_shader_parameter("wanderyn_has_ground", 1.0)
			var maps := maps_for(_map_texture_name(mi, i))
			if maps.is_empty():
				continue
			mat.set_shader_parameter("wanderyn_normal_map", maps[0])
			mat.set_shader_parameter("wanderyn_orm_map", maps[1])
			mat.set_shader_parameter("wanderyn_relief", MAP_RELIEF)
			mat.set_shader_parameter("wanderyn_parallax", MAP_PARALLAX)
			mat.set_shader_parameter("wanderyn_surface", 1.0)
			count += 1
	print("Surfaces: %d map textures, %d corners rounded, corners on %d surfaces in %d ms" % [count, rounded, annotated, edge_ms])
	return count


## The terrain's heights as a texture, in world metres, a texel to a grid point.
static func _ground_texture(ground: TerrainField) -> ImageTexture:
	var heights := PackedFloat32Array()
	heights.resize(ground.heights.size())
	var scale_y := ground.to_world.basis.y.y
	var offset_y := ground.to_world.origin.y
	for i in heights.size():
		heights[i] = ground.heights[i] * scale_y + offset_y
	var image := Image.create_from_data(ground.width, ground.depth, false, Image.FORMAT_RF,
		heights.to_byte_array())
	return ImageTexture.create_from_image(image)


## World x and z to the ground texture's UV: uv = xz * (x, y) + (z, w).
static func _ground_uv(ground: TerrainField) -> Vector4:
	# Grid point (0, 0) and (width - 1, depth - 1) in the world, at the texels' centres.
	var a := ground.to_world * Vector3(-(ground.width - 1) * 0.5, 0.0, -(ground.depth - 1) * 0.5)
	var b := ground.to_world * Vector3((ground.width - 1) * 0.5, 0.0, (ground.depth - 1) * 0.5)
	var texel := Vector2(1.0 / ground.width, 1.0 / ground.depth)
	var scale := (Vector2.ONE - texel) / Vector2(b.x - a.x, b.z - a.z)
	var offset := texel * 0.5 - Vector2(a.x, a.z) * scale
	return Vector4(scale.x, scale.y, offset.x, offset.y)


## goldsrc-godot names each surface for its texture, and the node too where it has one texture.
static func _map_texture_name(mi: MeshInstance3D, surface: int) -> String:
	var name := (mi.mesh as ArrayMesh).surface_get_name(surface) if mi.mesh is ArrayMesh else ""
	return name if not name.is_empty() else String(mi.name)


## The models' StandardMaterial3Ds under `root`, by their albedo texture's file name, and those of
## whatever is added under it later: before OvercastMaterials.watch(root), so its conversions
## (deferred, as these are, and queued after them) take the maps up.
static func watch(root: Node) -> void:
	if not enabled():
		return
	apply_models(root)
	var tree := root.get_tree()
	var on_added := func(node: Node) -> void:
		if node is GeometryInstance3D and root.is_ancestor_of(node):
			_apply_later.call_deferred(node)
	tree.node_added.connect(on_added)
	# A lambda, not a bound disconnect: Godot counts bound calls to one method as the same callable,
	# and OvercastMaterials.watch connects its own to the same signal.
	root.tree_exiting.connect(func() -> void: tree.node_added.disconnect(on_added), CONNECT_ONE_SHOT)


static func _apply_later(node: Node) -> void:
	if is_instance_valid(node):
		_apply_node(node)


static func apply_models(root: Node) -> int:
	var count := _apply_node(root)
	for node in root.find_children("*", "GeometryInstance3D", true, false):
		count += _apply_node(node)
	return count


static func _apply_node(node: Node) -> int:
	var mi := node as MeshInstance3D
	if mi == null or mi.mesh == null:
		return 0
	var count := 0
	for i in mi.mesh.get_surface_count():
		if _apply_material(mi.get_active_material(i) as StandardMaterial3D):
			count += 1
	if mi.material_override and _apply_material(mi.material_override as StandardMaterial3D):
		count += 1
	return count


## Gives `mat` its texture's maps, once (materials are shared between instances of a model).
static func _apply_material(mat: StandardMaterial3D) -> bool:
	if mat == null or mat.albedo_texture == null or mat.normal_enabled or mat.has_meta(&"surfaces"):
		return false
	mat.set_meta(&"surfaces", true)
	var path := mat.albedo_texture.resource_path
	if path.is_empty():
		return false
	var maps := maps_for(path.get_file().get_basename())
	if maps.is_empty():
		return false
	mat.normal_enabled = true
	mat.normal_texture = maps[0]
	mat.normal_scale = MODEL_RELIEF
	mat.ao_enabled = true
	mat.ao_texture = maps[1]
	mat.ao_texture_channel = BaseMaterial3D.TEXTURE_CHANNEL_RED
	mat.roughness = 1.0
	mat.roughness_texture = maps[1]
	mat.roughness_texture_channel = BaseMaterial3D.TEXTURE_CHANNEL_GREEN
	mat.metallic = 1.0
	mat.metallic_texture = maps[1]
	mat.metallic_texture_channel = BaseMaterial3D.TEXTURE_CHANNEL_BLUE
	mat.metallic_specular = 0.5
	return true
