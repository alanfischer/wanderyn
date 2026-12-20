extends SceneTree
## Runs sample.gd in Godot and prints what it said, a line each, as sample.cpp does.
##   godot --headless --script run_sample.gd -- sample.gd


func _init() -> void:
	var sample = load(OS.get_cmdline_user_args()[0]).new()
	sample.run()
	for line in sample.lines:
		print(line)
	quit(0)
