class_name Trail
extends RefCounted
## The path worn over the island by its people: from the boat and the huts to the outpost, over the
## neck of land to the cathedral's door, and round to its cellar. shaders/terrain.gdshader draws it
## (scripts/terrain_look.gd gives it to the ground), and scripts/ground_cover.gd keeps grass, heather
## and stones off it. It goes where the soldiers walk (their story points in island.map).

## In metres as in island.map times 0.025, x along its x and y along its -y: half a turn from the
## world, as goldsrc-godot lays a map.
const WAYS := [
	[[14.0, 82.0], [9.0, 75.0], [6.0, 68.0], [5.2, 60.8], [-6.0, 53.0], [-20.0, 43.0], [-35.2, 32.0],
		[-46.0, 24.0], [-55.0, 20.0], [-56.8, 14.0], [-56.8, 8.0]],
	[[-55.0, 20.0], [-48.0, 19.0], [-40.0, 16.0], [-33.0, 4.0], [-26.0, -11.0], [-17.0, -24.0], [-5.0, -36.0],
		[9.2, -49.6], [15.0, -56.0], [17.8, -58.4]],
	[[13.0, -54.5], [13.5, -64.0], [15.0, -73.0], [17.0, -81.0], [21.0, -85.5], [24.8, -85.0]],
]
const HALF_WIDTH := 0.6
const FADE := 0.9  ## Metres past that in which it wears out.
const CELL := 0.4  ## Metres to a point of the mask.

static var _mask: Image
static var _rect: Rect2


## How worn the ground is at world `xz`, 0 to 1.
static func worn_at(xz: Vector2, over: Rect2) -> float:
	var mask := mask_over(over)
	var p := ((xz - _rect.position) / CELL).round()
	if p.x < 0 or p.y < 0 or p.x >= mask.get_width() or p.y >= mask.get_height():
		return 0.0
	return mask.get_pixel(int(p.x), int(p.y)).r


## The wear over the world rectangle `over`, a point every CELL, 1 in its middle.
static func mask_over(over: Rect2) -> Image:
	if _mask and _rect == over:
		return _mask
	_rect = over
	var size := Vector2i((over.size / CELL).ceil()) + Vector2i.ONE
	_mask = Image.create_empty(size.x, size.y, false, Image.FORMAT_R8)
	var reach := HALF_WIDTH * 1.3 + FADE
	var cells := ceili(reach / CELL)
	var noise := FastNoiseLite.new()
	noise.seed = 3
	noise.frequency = 0.07
	for way: Array in WAYS:
		var line := _line(way)
		for i in line.size():
			# It wanders a little, and is wider here and narrower there.
			var on := line[i]
			var along := (line[mini(i + 1, line.size() - 1)] - line[maxi(i - 1, 0)]).normalized()
			on += along.orthogonal() * noise.get_noise_1d(i * 0.2) * 1.2
			var half := HALF_WIDTH * (1.0 + 0.5 * noise.get_noise_2d(i * 0.3, 50.0))
			var c := Vector2i(((on - over.position) / CELL).round())
			for y in range(maxi(c.y - cells, 0), mini(c.y + cells, size.y - 1) + 1):
				for x in range(maxi(c.x - cells, 0), mini(c.x + cells, size.x - 1) + 1):
					var d := (over.position + Vector2(x, y) * CELL).distance_to(on)
					var worn := 1.0 - smoothstep(half, half + FADE, d)
					if worn > _mask.get_pixel(x, y).r:
						_mask.set_pixel(x, y, Color(worn, 0.0, 0.0))
	return _mask


## A way's points in the world, joined in a curve, one every fifth of a metre.
static func _line(way: Array) -> PackedVector2Array:
	var curve := Curve2D.new()
	curve.bake_interval = 0.2
	for i in way.size():
		var a := -Vector2(way[maxi(i - 1, 0)][0], way[maxi(i - 1, 0)][1])
		var b := -Vector2(way[mini(i + 1, way.size() - 1)][0], way[mini(i + 1, way.size() - 1)][1])
		curve.add_point(-Vector2(way[i][0], way[i][1]), (a - b) / 6.0, (b - a) / 6.0)
	return curve.get_baked_points()
