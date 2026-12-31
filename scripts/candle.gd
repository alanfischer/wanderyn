extends Node3D
class_name Candle
## A candle, its flame built in: candles have no wanderyn_effect of their own.


func _ready() -> void:
	var flame := Flame.new()
	flame.sprite_frames = preload("res://assets/sprites/Terfire1/Terfire1.tres")
	flame.sprite_size = Vector2(0.05, 0.065)
	flame.flame_size = Vector2(0.018, 0.085)
	flame.ragged = 0.0
	flame.sparks = false
	flame.sound = false
	flame.light_range = 2.0
	flame.light_energy = 0.8
	# About the wick, which stands from 0.28 to 0.33.
	flame.position.y = 0.3
	add_child(flame)
