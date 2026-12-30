class_name CreatureLook
## What the creatures' looks share in Godot (darkling_look.gd, golem_look.gd, soldier.gd, frog.gd): their
## skins and their sounds.

const PAIN_SOUNDS := 5  # monster_pain1 to 5


## Puts skin number index on every mesh under node (original: setMaterialSkin). skin_map: a piece of a
## texture's name -> the textures it can be; all take the same index, so a creature's skins match.
static func skin(node: Node3D, skin_map: Dictionary, index: int) -> void:
	for mesh: MeshInstance3D in node.find_children("*", "MeshInstance3D", true, false):
		for surface in mesh.get_surface_override_material_count():
			var mat := mesh.get_active_material(surface) as StandardMaterial3D
			if mat == null or mat.albedo_texture == null:
				continue
			for piece: String in skin_map:
				if not piece.to_lower() in mat.albedo_texture.resource_path.to_lower():
					continue
				var variants: Array = skin_map[piece]
				var worn: StandardMaterial3D = mat.duplicate()
				worn.albedo_texture = load(variants[index % variants.size()])
				mesh.set_surface_override_material(surface, worn)
				break


## A sound from node, once.
static func sound(node: Node3D, stream: AudioStream, volume_db: float = 0.0, max_distance: float = 20.0) -> void:
	if stream == null:
		return
	var audio := AudioStreamPlayer3D.new()
	audio.stream = stream
	audio.volume_db = volume_db
	audio.max_distance = max_distance
	audio.bus = "SFX"
	node.add_child(audio)
	audio.play()
	audio.finished.connect(audio.queue_free)


## A monster's cry.
static func pain(node: Node3D, max_distance: float = 20.0) -> void:
	sound(node, load("res://assets/sounds/monster_pain%d.ogg" % randi_range(1, PAIN_SOUNDS)), 0.0, max_distance)
