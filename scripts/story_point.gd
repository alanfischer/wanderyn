extends Node3D
class_name StoryPoint
## Story Point - marker node for narrative waypoints
##
## Spawned from `wanderyn_story` entities. Each point has a character name
## and sequence number to coordinate soldier dialogue/movement.

var character_name: String = ""  # "Bob", "Jeff", "Fred"
var point_number: int = 0        # 1, 2, 3...


## The key StoryManager knows it by: "Bob_2".
var key: String:
	get:
		return "%s_%d" % [character_name, point_number]


func setup(ent: Dictionary) -> void:
	character_name = ent.get("targetname", "")
	point_number = int(ent.get("number", "0"))
