extends Node3D
class_name StoryPoint
## Story Point - marker node for narrative waypoints
##
## Spawned from `wanderyn_story` entities. Each point has a character name
## and sequence number to coordinate soldier dialogue/movement.

var character_name: String = ""  # "Bob", "Jeff", "Fred"
var point_number: int = 0        # 1, 2, 3...
