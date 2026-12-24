class_name Shore
extends StaticBody3D
## Keeps the player out of the water: an unseen wall that stands along the waterline, built as the
## level starts from where the terrain's heightmap goes under. The player slides along it as along
## any wall. What they drop stops at it too, or it could not be fetched back; everyone else passes.
##
## Ground below the water's level is not water where a map's own floor lies over it: the pit the
## cathedral's cellar stands in is a hole in the terrain, and the way on.

const LAYER := 8  ## Collision layer 4: the player's mask (scenes/player.tscn) and the items'.
const STRIDE := 4  ## Terrain cells to a step of the wall: the source heightmap's own points.
const ABOVE := 0.2  ## The wall stands where the ground is this far over the water, so feet stay dry.
const BOTTOM := -5.0  ## The wall's foot and top, from the water's level: over any jump.
const TOP := 60.0

@export var terrain: Node3D
@export var water_level := -5.0

var _field: TerrainField
var _size := Vector2i.ZERO  # the steps' corners, each way
var _heights := PackedFloat32Array()  # over the wall's line, at each corner; negative in the water


func _ready() -> void:
	collision_layer = LAYER
	collision_mask = 0
	# The map's floors must be in the physics space for _roofed's rays.
	await get_tree().physics_frame
	await get_tree().physics_frame
	_field = TerrainField.of(terrain) if terrain else null
	if _field == null:
		push_warning("Shore: no terrain heightmap to follow")
		return
	_read_heights()
	_drain_pits()
	var line := waterline()
	if line.is_empty():
		return
	var shape := ConcavePolygonShape3D.new()
	shape.backface_collision = true
	shape.set_faces(_wall(line))
	var node := CollisionShape3D.new()
	node.name = "Wall"
	node.shape = shape
	add_child(node)
	node.global_transform = Transform3D.IDENTITY


## The water's edge as pairs of world points, a segment each (marching squares).
func waterline() -> PackedVector2Array:
	var line := PackedVector2Array()
	for z in _size.y - 1:
		for x in _size.x - 1:
			var corners: Array[Vector2i] = [
				Vector2i(x, z), Vector2i(x + 1, z), Vector2i(x + 1, z + 1), Vector2i(x, z + 1)]
			# Where the line crosses the square's sides: none, two or all four of them, each a point
			# the next square shares, so the wall has no gaps. Four, taken in turn, make two lines.
			for i in 4:
				var a := corners[i]
				var b := corners[(i + 1) % 4]
				var ha := _height(a)
				var hb := _height(b)
				if (ha < 0.0) != (hb < 0.0):
					line.append(_world(Vector2(a).lerp(Vector2(b), ha / (ha - hb))))
	return line


func _read_heights() -> void:
	_size = Vector2i((_field.width - 1) / STRIDE + 1, (_field.depth - 1) / STRIDE + 1)
	_heights.resize(_size.x * _size.y)
	for z in _size.y:
		for x in _size.x:
			var h := _field.heights[z * STRIDE * _field.width + x * STRIDE]
			_heights[z * _size.x + x] = (_field.to_world * Vector3(0.0, h, 0.0)).y - water_level - ABOVE


## Raises each pool that a map's floor lies over out of the water: the cellar's pit.
func _drain_pits() -> void:
	var seen := PackedByteArray()
	seen.resize(_heights.size())
	for start in _heights.size():
		if _heights[start] >= 0.0 or seen[start]:
			continue
		var pool := PackedInt32Array([start])
		seen[start] = 1
		var deepest := start
		var next := 0
		while next < pool.size():
			var at := pool[next]
			next += 1
			if _heights[at] < _heights[deepest]:
				deepest = at
			var c := Vector2i(at % _size.x, at / _size.x)
			for step: Vector2i in [Vector2i.LEFT, Vector2i.RIGHT, Vector2i.UP, Vector2i.DOWN]:
				var n := c + step
				if n.x < 0 or n.y < 0 or n.x >= _size.x or n.y >= _size.y:
					continue
				var i := n.y * _size.x + n.x
				if _heights[i] < 0.0 and not seen[i]:
					seen[i] = 1
					pool.append(i)
		if _roofed(Vector2i(deepest % _size.x, deepest / _size.x)):
			for i in pool:
				_heights[i] = 1.0


## Whether something of the map's stands over the terrain at a corner.
func _roofed(corner: Vector2i) -> bool:
	var xz := _world(corner)
	var ground := _height(corner) + water_level + ABOVE
	var query := PhysicsRayQueryParameters3D.create(
		Vector3(xz.x, water_level + TOP, xz.y), Vector3(xz.x, ground + 0.1, xz.y), 1)
	var hit := get_world_3d().direct_space_state.intersect_ray(query)
	return not hit.is_empty() and hit.collider != _field.body


func _height(corner: Vector2i) -> float:
	return _heights[corner.y * _size.x + corner.x]


func _world(corner: Vector2) -> Vector2:
	var at := _field.to_world * Vector3(
		corner.x * STRIDE - (_field.width - 1) * 0.5, 0.0, corner.y * STRIDE - (_field.depth - 1) * 0.5)
	return Vector2(at.x, at.z)


## The line stood up into a wall, two triangles to a segment.
func _wall(line: PackedVector2Array) -> PackedVector3Array:
	var faces := PackedVector3Array()
	var low := water_level + BOTTOM
	var high := water_level + TOP
	for i in range(0, line.size(), 2):
		var a := line[i]
		var b := line[i + 1]
		if a.is_equal_approx(b):
			continue
		var a0 := Vector3(a.x, low, a.y)
		var b0 := Vector3(b.x, low, b.y)
		var a1 := Vector3(a.x, high, a.y)
		var b1 := Vector3(b.x, high, b.y)
		faces.append_array([a0, b0, a1, b0, b1, a1])
	return faces
