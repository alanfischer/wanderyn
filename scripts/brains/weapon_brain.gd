extends "weapon_brain_host.gd"
## What a held weapon does when its holder uses it: a blow (or a shot) at a time, the next only
## once the last has finished. One copy for every build, as pickup_brain.gd: Godot runs this
## (scripts/weapon.gd), and the calculator its C++ (native/src/weapon_gen.h, through
## native/src/item.h).
##
## Its host (weapon_brain_host.gd, native/src/item.h) is the weapon's body: its swing (an
## animation, a sound), what its blow does (whoever is within its reach hurt, or a bolt fired),
## and telling the brain when the swing is over.

var busy := false  # swinging


## The holder uses it: a swing and its blow, unless one is under way.
func use() -> void:
	if busy:
		return
	busy = true
	swing()
	strike()


## The swing is over: the next use swings again.
func finished() -> void:
	busy = false
