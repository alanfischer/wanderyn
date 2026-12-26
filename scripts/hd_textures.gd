class_name HdTextures
extends RefCounted
## The desktop's sharper map textures (Quality.full_textures: Forward+, not a phone). The maps'
## own textures.wad holds 256-texel textures, and the maps spread one over 6.4 m of wall: 2.5 cm a
## texel, soft from a step away. assets/textures_hd/ holds a stand-in for each (tools/hd_textures.py
## makes them): the most-seen stone, floor and planks rebuilt from photo-scanned textures with the
## original's colour and stains, the rest upscaled four times. The maps' texture coordinates run
## over the whole texture whatever its size, so a stand-in drops in where the original was.
##
## The stand-ins are left out of the browser's download (export_presets.cfg) and never loaded on
## a phone, the Compatibility renderer, or with `-- --classic-textures` on the command line.

const DIR := "res://assets/textures_hd/"


## Each map surface whose texture has a stand-in, given it. The importer names each surface's
## MeshInstance3D after its texture and shares one material between the surfaces of a texture.
static func apply(map_root: Node) -> void:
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
## its extension), or null where there is none or the device draws the originals.
static func stand_in(name: String) -> Texture2D:
	if not Quality.full_textures():
		return null
	var path := DIR + name + ".webp"
	return load(path) as Texture2D if ResourceLoader.exists(path) else null
