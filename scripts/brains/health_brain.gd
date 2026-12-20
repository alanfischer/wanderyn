extends "health_brain_host.gd"
## A creature's health: a blow takes some, none can land again for half a second, and none at all
## once it is dead. One copy for every build, as pickup_brain.gd: Godot runs this
## (scripts/creature.gd), and the calculator its C++ (native/src/health_gen.h, through
## native/src/creature.h).
##
## Its host (health_brain_host.gd, native/src/creature.h) is the creature's body: what it does
## when hurt (turns on whoever hurt it) and when it dies. Times are seconds.

const COOLDOWN := 0.5  # no blow lands for this long after one

var health := 1.0
var dead := false
var cooldown := 0.0


func think(dt: float) -> void:
	if cooldown > 0.0:
		cooldown -= dt


## A blow of amount: true if it landed.
func hurt(amount: float) -> bool:
	if dead or cooldown > 0.0:
		return false
	health -= amount
	cooldown = COOLDOWN
	if health <= 0.0:
		dead = true
		die()
	else:
		hit()
	return true
