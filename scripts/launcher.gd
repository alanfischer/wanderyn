extends Control
## Launcher Menu
##
## Simple menu to select which scene to load.


func _ready() -> void:
	$VBox/IslandBtn.pressed.connect(_on_island_pressed)
	$VBox/CathedralBtn.pressed.connect(_on_cathedral_pressed)
	$VBox/ViewerBtn.pressed.connect(_on_viewer_pressed)
	$VBox/QuitBtn.pressed.connect(_on_quit_pressed)


func _on_island_pressed() -> void:
	get_tree().change_scene_to_file("res://scenes/levels/island.tscn")


func _on_cathedral_pressed() -> void:
	get_tree().change_scene_to_file("res://scenes/levels/cathedral.tscn")


func _on_viewer_pressed() -> void:
	get_tree().change_scene_to_file("res://scenes/main.tscn")


func _on_quit_pressed() -> void:
	get_tree().quit()
