extends Resource
## What a level works out from its ground as it starts, worked out ahead for the browser and the Quest, where it
## takes seconds: where rain stops (scripts/weather.gd) and the lie of the grass and stones
## (scripts/ground_cover.gd). web/build.sh and deploy_quest.sh make it anew for each export with tools/bake_level.gd,
## so it is never older than the level; anywhere else, and without one, the level works it out.

@export var rain_floor: Resource
## GroundCover.lay()'s chunks.
@export var chunks: Array[Dictionary] = []


static func path_for(scene_path: String) -> String:
	return scene_path.get_basename() + "_bake.res"


## The bake of the level `node` was saved in, or null.
static func of(node: Node) -> Resource:
	if not (OS.has_feature("web") or OS.has_feature("mobile")) or node.owner == null:
		return null
	var path := path_for(node.owner.scene_file_path)
	return load(path) if ResourceLoader.exists(path) else null
