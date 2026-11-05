extends Node3D
class_name Candle
## A candle, its flame built in: candles have no wanderyn_effect of their own.


func _ready() -> void:
	var flame := Flame.new()
	flame.sprite_frames = preload("res://assets/sprites/Terfire1/Terfire1.tres")
	flame.sprite_size = Vector2(0.05, 0.065)
	flame.sparks = false
	flame.sound = false
	flame.light_range = 2.0
	flame.light_energy = 0.8
	# On the wick, a little down into the sprite's dark margin.
	flame.position.y = 0.33
	add_child(flame)
