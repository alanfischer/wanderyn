extends RefCounted
## What a crossbow bolt's brain (crossbow_brain.gd) sees and does in Godot: its body
## (scripts/bolt.gd), which each function here hands on to by the same name.
## extern/lite-godot/tools/gdsub.py --forward writes the same host, from this file, for the C++ it makes of
## crossbow_brain.gd.

var body  # the bolt


## Off it goes, from there, at velocity, straight. The body calls the brain's met() when it meets
## something other than whoever shot it.
func launch(from: Vector3, velocity: Vector3) -> void:
	body.launch(from, velocity)


## How many there are that a bolt can hurt, numbered from 0; the numbers hold through a met().
func targets() -> int:
	return body.targets()


## Whether number i is there, and alive.
func target_here(i: int) -> bool:
	return body.target_here(i)


## Where number i stands.
func target_at(i: int) -> Vector3:
	return body.target_at(i)


## Whether number i is what the bolt met.
func struck(i: int) -> bool:
	return body.struck(i)


func hurt(i: int, damage: float) -> void:
	body.hurt(i, damage)


## Gone, having met nothing.
func vanish() -> void:
	body.vanish()


## Its burst, and it is gone.
func explode(at: Vector3) -> void:
	body.explode(at)
