class_name Classic
## The classic version, chosen on the title screen (scripts/story_manager.gd): the original game's own models for
## the soldiers, the darklings, the golem, the frogs, the lifeboat and the golem's rock, in place of those tools/model_art.py makes. Their bones and
## animations are the same, so only the mesh on them changes, and everything else goes on as it was.
##
## The browser has no such choice: its export leaves assets/models/classic out. Nor do the native builds.

## By the name of the mesh, the same in both.
const MODELS := {
	&"soldier": "res://assets/models/classic/Soldier/soldier.glb",
	&"darkling": "res://assets/models/classic/Darkling/darkling.glb",
	&"golem": "res://assets/models/classic/Golem/golem.glb",
	&"frog": "res://assets/models/classic/Frog/frog.glb",
	&"lifeboat": "res://assets/models/classic/Lifeboat/lifeboat.glb",
	&"rocka": "res://assets/models/classic/Rocks/rocka.glb",
}

## Whether it is the one being played.
static var on := false


## Whether this build has it.
static func here() -> bool:
	return ResourceLoader.exists(MODELS[&"soldier"])


## Plays it from here on: what is in the level already changes, and what spawns later comes so (level_loader.gd).
static func play(level: Node) -> void:
	on = true
	dress(level)
	for creature in level.get_tree().get_nodes_in_group(&"actors"):
		if creature.has_method(&"put_on_skin"):
			creature.put_on_skin()


## Puts the classic mesh on every model at or under a node that has one.
static func dress(node: Node) -> void:
	for its: MeshInstance3D in node.find_children("*", "MeshInstance3D", true, false):
		if not MODELS.has(its.name):
			continue
		var model := (load(MODELS[its.name]) as PackedScene).instantiate()
		var classic: MeshInstance3D = model.find_children(its.name, "MeshInstance3D", true, false)[0]
		classic.owner = null
		classic.get_parent().remove_child(classic)
		classic.transform = its.transform
		classic.skeleton = its.skeleton
		var parent := its.get_parent()
		var place := its.get_index()
		parent.remove_child(its)
		its.free()
		# A node of its own, not the old one's with another mesh, for the sky to shade with its clouds as it
		# does whatever spawns (OvercastMaterials.watch).
		parent.add_child(classic)
		parent.move_child(classic, place)
		model.free()
