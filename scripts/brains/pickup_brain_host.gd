extends RefCounted
## What a pickup's brain (pickup_brain.gd) sees and does in Godot: its body (scripts/item.gd),
## which each function here hands on to by the same name. extern/lite-godot/tools/gdsub.py --forward writes
## the same host, from this file, for the C++ it makes of pickup_brain.gd.

var body  # the pickup



## Whoever touched it is alive.
func toucher_alive() -> bool:
	return body.toucher_alive()


## Gives it to whoever touched it: false if they don't take it.
func give() -> bool:
	return body.give()


## Seconds till it comes back once taken; 0, never.
func respawn_time() -> float:
	return body.respawn_time()


## Gone from the world (held, or taken till it respawns).
func disappear() -> void:
	body.disappear()


## Back in the world after its respawn time.
func reappear() -> void:
	body.reappear()
