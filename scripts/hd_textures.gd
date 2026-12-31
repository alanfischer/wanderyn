class_name HdTextures
extends RefCounted
## Sharper map textures (Quality.full_textures: not a phone). The maps' own textures.wad holds
## 256-texel textures, and the maps spread one over 6.4 m of wall: 2.5 cm a texel, soft from a step
## away. assets/textures_hd/ holds a stand-in for each (tools/hd_textures.py makes them): the
## most-seen stone, floor and planks rebuilt from photo-scanned textures with the original's colour
## and stains, the rest upscaled four times. The maps' texture coordinates run over the whole
## texture whatever its size, so a stand-in drops in where the original was.
##
## The browser gets half-size copies (assets/textures_web/), a quarter of the download and the
## memory, and not in its first download: web/build.sh packs them into a textures-*.zip beside the
## page, which fetch() downloads once the game is running, keeps in the browser's storage for the
## next visit, and mounts, and the maps already shown take them then (`-- --web-textures` shows the
## browser's copies on the desktop). A phone or tablet never loads them, nor anything with
## `-- --classic-textures` on the command line.

const DIR := "res://assets/textures_hd/"
const WEB_DIR := "res://assets/textures_web/"
## Beside the page, the name of the current pack (web/build.sh writes both).
const WEB_INDEX := "textures.txt"

static var _maps: Array[WeakRef] = []
static var _fetching := false


## Each map surface whose texture has a stand-in, given it, now or once the browser's pack is in.
## The importer names each surface's MeshInstance3D after its texture and shares one material
## between the surfaces of a texture.
static func apply(map_root: Node) -> void:
	_maps.append(weakref(map_root))
	var done := {}
	for mi: MeshInstance3D in map_root.find_children("*", "MeshInstance3D", true, false):
		var tex := stand_in(String(mi.name))
		if tex == null:
			continue
		for i in mi.get_surface_override_material_count():
			var mat := mi.get_active_material(i) as ShaderMaterial
			if mat and not done.has(mat) and mat.get_shader_parameter("albedo_texture") != null:
				mat.set_shader_parameter("albedo_texture", tex)
				done[mat] = true


## The stand-in for the texture called `name` (a .wad texture's name, or a .bmp's file name without
## its extension), or null where there is none, it isn't here yet, or the device draws the originals.
static func stand_in(name: String) -> Texture2D:
	if not Quality.full_textures():
		return null
	var web := OS.has_feature("web") or "--web-textures" in OS.get_cmdline_user_args()
	var path := (WEB_DIR if web else DIR) + name + ".webp"
	return load(path) as Texture2D if ResourceLoader.exists(path) else null


## In the browser, the pack of stand-ins: from the browser's storage if this page's pack was kept
## there on an earlier visit, otherwise downloaded beside the page. `host` is any node in the tree.
static func fetch(host: Node) -> void:
	if _fetching or not OS.has_feature("web") or not Quality.full_textures():
		return
	_fetching = true
	var page := str(JavaScriptBridge.eval("location.href", true))
	var index := HTTPRequest.new()
	host.get_tree().root.add_child.call_deferred(index)
	await index.ready
	index.request_completed.connect(func(result: int, code: int, _h: PackedStringArray, body: PackedByteArray) -> void:
		index.queue_free()
		var pack := body.get_string_from_utf8().strip_edges()
		if result != HTTPRequest.RESULT_SUCCESS or code != 200 or not pack.is_valid_filename():
			push_warning("HdTextures: no %s beside the page (%d, %d)" % [WEB_INDEX, result, code])
			return
		var kept := "user://" + pack
		if FileAccess.file_exists(kept):
			_mount(kept)
		else:
			_download(host, _beside(page, pack), kept))
	index.request(_beside(page, WEB_INDEX))


## In memory and then to `kept`, not by HTTPRequest.download_file: Godot 4.7 deletes that file as it
## finishes wherever it was not told the length ahead, which in a browser is always.
static func _download(host: Node, url: String, kept: String) -> void:
	var http := HTTPRequest.new()
	host.get_tree().root.add_child(http)
	http.request_completed.connect(func(result: int, code: int, _h: PackedStringArray, body: PackedByteArray) -> void:
		http.queue_free()
		if result != HTTPRequest.RESULT_SUCCESS or code != 200:
			push_warning("HdTextures: could not download %s (%d, %d)" % [url, result, code])
			return
		# Only the newest pack is kept.
		for old in DirAccess.get_files_at("user://"):
			if old.begins_with("textures-"):
				DirAccess.remove_absolute("user://" + old)
		var file := FileAccess.open(kept, FileAccess.WRITE)
		if file == null or not file.store_buffer(body):
			push_warning("HdTextures: could not keep %s" % kept)
			return
		file.close()
		_mount(kept))
	http.request(url)


## The pack's files join the game's, the game's own winning where both have one, and the maps
## shown take their stand-ins.
static func _mount(pack: String) -> void:
	if not ProjectSettings.load_resource_pack(pack, false):
		push_warning("HdTextures: could not open %s" % pack)
		DirAccess.remove_absolute(pack)
		return
	var maps := _maps.duplicate()
	_maps.clear()
	for ref in maps:
		var map_root: Node = ref.get_ref()
		if map_root and map_root.is_inside_tree():
			apply(map_root)


static func _beside(page: String, file: String) -> String:
	return page.substr(0, page.rfind("/") + 1) + file
