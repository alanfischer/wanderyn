class_name BspConverter
extends RefCounted
## Converts a raw .bsp file to a Godot scene using the GoldSrcBSP plugin,
## then caches the result in user://resources/maps/.

const SCALE := 0.025
const OVERBRIGHT := 2.0
const CACHE_DIR := "user://resources/maps"
# The cache key is stamped inside the .scn root as metadata, so it travels with the file:
# CACHE_VERSION for what this script bakes, and the GoldSrcBSP extension's pipeline id
# (a hash of its C++ source) for what the extension builds. Either changing reconverts.
const VERSION_META := &"cache_version"
const VERSION_PROPERTY := "metadata/cache_version"
const PIPELINE_META := &"pipeline_id"
const PIPELINE_PROPERTY := "metadata/pipeline_id"
# v4: stripped BSP blob baked as "bsp_data" so Hop collides against the clip hulls instead
#     of the render faces; the unused pvs_data blob is dropped; the version moved from a
#     sidecar file into the scene.
const CACHE_VERSION := 4


## Convert bsp_name (no extension) and return the instantiated scene root,
## or null on failure. Uses a version-stamped cache so conversion only runs once.
func convert(bsp_name: String) -> Node3D:
	var scn_path := "%s/%s.scn" % [CACHE_DIR, bsp_name]
	if FileAccess.file_exists(scn_path):
		# Loading the PackedScene to read the stamp is cheap: sub-resources aren't built
		# until instantiate().
		var cached := load(scn_path) as PackedScene
		if _scene_root_meta(cached, VERSION_PROPERTY, 0) == CACHE_VERSION \
				and str(_scene_root_meta(cached, PIPELINE_PROPERTY, "")) == pipeline_id():
			print("BspConverter: cache hit for %s" % bsp_name)
			return cached.instantiate()
		print("BspConverter: %s cache is stale, reconverting" % bsp_name)

	DirAccess.make_dir_recursive_absolute(CACHE_DIR)

	var bsp_path := "res://assets/maps/%s.bsp" % bsp_name
	if not FileAccess.file_exists(bsp_path):
		push_warning("BspConverter: BSP not found: %s" % bsp_path)
		return null

	if not ClassDB.class_exists(&"GoldSrcBSP"):
		push_warning("BspConverter: GoldSrcBSP plugin not available")
		return null

	print("BspConverter: converting %s ..." % bsp_name)
	var t0 := Time.get_ticks_msec()

	var bsp = ClassDB.instantiate(&"GoldSrcBSP")
	bsp.set_scale_factor(SCALE)
	bsp.shader_lightstyles = true
	bsp.load_bsp(bsp_path)

	for wad in _load_wads(bsp):
		bsp.add_wad(wad)

	bsp.build_mesh()
	_apply_overbright(bsp, OVERBRIGHT)

	var root := Node3D.new()
	root.name = bsp_name

	if bsp.has_method("get_lightstyle_image"):
		var ls_image = bsp.get_lightstyle_image()
		var ls_texture = bsp.get_lightstyle_texture()
		if ls_image and ls_texture:
			root.set_meta("lightstyle_image", ls_image)
			root.set_meta("lightstyle_texture", ls_texture)

	if bsp.has_method("bake_light_grid"):
		var light_grid: Dictionary = bsp.bake_light_grid(32.0)
		if not light_grid.is_empty():
			root.set_meta("light_grid", light_grid)

	# Hop finds the clip hulls by walking up from each "bsp_model" body to the node
	# carrying "bsp_data"; without it, it falls back to colliding with render faces.
	# build_mesh() parked the blob on the BSP node, which is freed below.
	var bsp_blob: PackedByteArray = bsp.get_meta("bsp_data", PackedByteArray())
	if bsp_blob.is_empty():
		push_warning("BspConverter: %s has no bsp_data; Hop will use render-face collision" % bsp_name)
	else:
		root.set_meta("bsp_data", bsp_blob)

	root.set_meta(VERSION_META, CACHE_VERSION)
	root.set_meta(PIPELINE_META, pipeline_id())

	for child in bsp.get_children():
		bsp.remove_child(child)
		root.add_child(child)
	bsp.free()
	_set_owner_recursive(root, root)

	var scene := PackedScene.new()
	var pack_err := scene.pack(root)
	if pack_err != OK:
		push_warning("BspConverter: failed to pack %s: %s" % [bsp_name, error_string(pack_err)])
		root.free()
		return null

	var save_err := ResourceSaver.save(scene, scn_path)
	if save_err != OK:
		push_warning("BspConverter: failed to save %s: %s" % [scn_path, error_string(save_err)])
		root.free()
		return null

	DirAccess.remove_absolute("%s/%s.version" % [CACHE_DIR, bsp_name])  # legacy sidecar

	var elapsed := Time.get_ticks_msec() - t0
	print("BspConverter: converted %s in %dms" % [bsp_name, elapsed])

	root.free()
	return (ResourceLoader.load(scn_path, "", ResourceLoader.CACHE_MODE_REPLACE) as PackedScene).instantiate()


## This build's GoldSrcBSP pipeline id, or "" when the extension is too old to report one.
static func pipeline_id() -> String:
	if not ClassDB.class_exists(&"GoldSrcBSP"):
		return ""
	if not ClassDB.class_has_method(&"GoldSrcBSP", &"get_pipeline_id", true):
		return ""
	return str(ClassDB.class_call_static(&"GoldSrcBSP", &"get_pipeline_id"))


## Read one root-node property off a packed scene without instantiating it.
static func _scene_root_meta(scene: PackedScene, property: String, fallback: Variant) -> Variant:
	if scene == null:
		return fallback
	var state := scene.get_state()
	if state == null or state.get_node_count() == 0:
		return fallback
	for i in state.get_node_property_count(0):
		if state.get_node_property_name(0, i) == property:
			return state.get_node_property_value(0, i)
	return fallback


func _load_wads(bsp) -> Array:
	var wads: Array = []
	if not ClassDB.class_exists(&"GoldSrcWAD"):
		push_warning("BspConverter: GoldSrcWAD not available")
		return wads

	var wad_string := ""
	for ent in bsp.get_entities():
		if ent.get("classname", "") == "worldspawn":
			wad_string = ent.get("wad", "")
			break

	var loaded_names := {}
	for wad_path in wad_string.split(";", false):
		var wad_name := wad_path.get_file().to_lower()
		if wad_name.is_empty() or loaded_names.has(wad_name):
			continue
		var full_path := "res://assets/maps/" + wad_name
		if not FileAccess.file_exists(full_path):
			push_warning("BspConverter: WAD not found: %s" % full_path)
			continue
		var wad = ClassDB.instantiate(&"GoldSrcWAD")
		if wad.load_wad(full_path) != OK:
			push_warning("BspConverter: failed to load WAD: %s" % full_path)
			wad.free()
			continue
		wads.append(wad)
		loaded_names[wad_name] = true

	print("BspConverter: loaded %d WAD(s): %s" % [wads.size(), ", ".join(loaded_names.keys())])
	return wads


func _apply_overbright(node: Node, scale: float) -> void:
	for child in node.get_children():
		if child is MeshInstance3D:
			var mesh: Mesh = child.mesh
			if mesh:
				for surf_idx in mesh.get_surface_count():
					var mat := mesh.surface_get_material(surf_idx)
					if mat is ShaderMaterial:
						mat.set_shader_parameter("overbright", scale)
					elif mat is StandardMaterial3D and mat.detail_enabled:
						mat.albedo_color = Color(scale, scale, scale)
		else:
			_apply_overbright(child, scale)


func _set_owner_recursive(node: Node, p_owner: Node) -> void:
	for child in node.get_children():
		child.owner = p_owner
		_set_owner_recursive(child, p_owner)
