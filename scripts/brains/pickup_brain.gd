extends "pickup_brain_host.gd"
## When something lying in the world can be picked up: Wanderyn's oar, sword and crossbow, and
## the same rule for any pickup a game has (Wizardwars' spellbooks, mana and health). One copy
## for every build: Godot runs this file as it is (scripts/item.gd), and the calculator runs the
## C++ native/tools/gdsub.py makes of it (native/src/pickup_gen.h, through native/src/item.h).
##
## It only decides. Its host (pickup_brain_host.gd, and native/src/item.h for C++) is the
## pickup's body: whoever touched it, whether they take it (what taking it means is the game's:
## held as a weapon, a spell learnt, mana poured), and showing or hiding it.
##
## The game calls touched() when someone touches it (as they come into reach, or every so often
## while they stay there, as the game likes), dropped() when whoever held it lets it go, and
## think() with the time since the last. Times are seconds.

const RETAKE := 1.0  # a dropped pickup can't be taken again for this long (Item.dropped)

var available := true  # lying there to be taken
var retake_wait := 0.0
var respawn_wait := 0.0


func think(dt: float) -> void:
	if retake_wait > 0.0:
		retake_wait -= dt
	if not available and respawn_wait > 0.0:
		respawn_wait -= dt
		if respawn_wait <= 0.0:
			available = true
			reappear()


## Someone touched it. Theirs if it is there to be taken, they are alive and they take it (a
## pickup they have no room for stays for someone who has); then it is gone, back in its
## respawn time if it has one. True if they took it.
func touched() -> bool:
	if not available or retake_wait > 0.0:
		return false
	if not toucher_alive():
		return false
	if not give():
		return false
	taken()
	return true


## Taken another way than by a touch (a weapon carried from the last level).
func taken() -> void:
	available = false
	disappear()
	respawn_wait = respawn_time()


## Let go of by whoever held it, back in the world.
func dropped() -> void:
	available = true
	retake_wait = RETAKE
