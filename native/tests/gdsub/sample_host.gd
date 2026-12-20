extends RefCounted
## The host of sample.gd: what it can call, in Godot. sample.cpp has its twin for the C++.

var lines := PackedStringArray()


func run() -> void:
	pass


func out(x: int) -> void:
	lines.append(str(x))


func out_real(x: float) -> void:
	lines.append("%.4f" % x)


func out_bool(b: bool) -> void:
	lines.append("true" if b else "false")
