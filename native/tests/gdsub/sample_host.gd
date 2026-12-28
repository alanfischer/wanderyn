extends RefCounted
## The host of sample.gd: what it can call, in Godot. sample.cpp has its twin for the C++.

var lines := PackedStringArray()


func run() -> void:
	pass


func out(x: int) -> void:
	lines.append(str(x))


func out_real(x: float) -> void:
	lines.append("%.4f" % x)


func out_vec(v: Vector3) -> void:
	lines.append("%.4f %.4f %.4f" % [v.x, v.y, v.z])


## A place, one for each k, its parts exact in binary.
func corner(k: int) -> Vector3:
	return Vector3(k * 0.5, 4 - k, k * k * 0.25)


func out_bool(b: bool) -> void:
	lines.append("true" if b else "false")
