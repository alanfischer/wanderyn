class_name BspConverter
extends RefCounted
## Converts a raw .bsp file to a Godot scene using the GoldSrcBSP plugin,
## then caches the result in user://resources/maps/.

const SCALE := 0.025
const OVERBRIGHT := 2.0
const CACHE_DIR := "user://resources/maps"
const CACHE_VERSION := 3  # v3: pvs_data blob baked into scene root metadata.


## Convert bsp_name (no extension) and return the instantiated scene root,
## or null on failure. Uses a version-stamped cache so conversion only runs once.
func convert(bsp_name: String) -> Node3D:
	var scn_path := "%s/%s.scn" % [CACHE_DIR, bsp_name]
	if FileAccess.file_exists(scn_path) and _cache_version_matches(bsp_name):
		print("BspConverter: cache hit for %s" % bsp_name)
		return (load(scn_path) as PackedScene).instantiate()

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
	print("BspConverter: build_mesh done")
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

	if bsp.has_method("get_pvs_blob"):
		print("BspConverter: extracting PVS ...")
		var pvs_blob: PackedByteArray = bsp.get_pvs_blob()
		if not pvs_blob.is_empty():
			root.set_meta("pvs_data", pvs_blob)
		print("BspConverter: PVS done")

	print("BspConverter: reparenting children ...")
	for child in bsp.get_children():
		bsp.remove_child(child)
		root.add_child(child)
	bsp.free()
	_set_owner_recursive(root, root)
	print("BspConverter: packing scene ...")

	var scene := PackedScene.new()
	var pack_err := scene.pack(root)
	if pack_err != OK:
		push_warning("BspConverter: failed to pack %s: %s" % [bsp_name, error_string(pack_err)])
		root.free()
		return null

	print("BspConverter: saving scene ...")
	var save_err := ResourceSaver.save(scene, scn_path)
	if save_err != OK:
		push_warning("BspConverter: failed to save %s: %s" % [scn_path, error_string(save_err)])
		root.free()
		return null

	var version_file := FileAccess.open(_cache_version_path(bsp_name), FileAccess.WRITE)
	if version_file:
		version_file.store_string(str(CACHE_VERSION))
		version_file.close()

	var elapsed := Time.get_ticks_msec() - t0
	print("BspConverter: converted %s in %dms" % [bsp_name, elapsed])

	root.free()
	return (load(scn_path) as PackedScene).instantiate()


func _cache_version_path(bsp_name: String) -> String:
	return "%s/%s.version" % [CACHE_DIR, bsp_name]


func _cache_version_matches(bsp_name: String) -> bool:
	var f := FileAccess.open(_cache_version_path(bsp_name), FileAccess.READ)
	if f == null:
		return false
	var version := int(f.get_as_text().strip_edges())
	f.close()
	return version == CACHE_VERSION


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
