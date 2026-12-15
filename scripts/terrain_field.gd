class_name TerrainField
extends RefCounted
## The terrain's heights and colour, read on the CPU: its HeightMapShape3D (scripts/import/
## terrain_import.gd builds one at import) and its material's colour map, in world space.

var width := 0
var depth := 0
var heights := PackedFloat32Array()
## Grid space (x and z in cells, centred, y the stored height) to world, and back.
var to_world := Transform3D.IDENTITY
var from_world := Transform3D.IDENTITY
var body: CollisionObject3D
## The colour map's UVs at the grid's first and last points (the shape's uv_lo and uv_hi).
var uv_lo := Vector2.ZERO
var uv_hi := Vector2.ONE
var _albedo: Image


## The field of `terrain`, or null if it has no heightmap collision. It must be in the tree.
static func of(terrain: Node3D) -> TerrainField:
	for node in terrain.find_children("*", "CollisionShape3D", true, false):
		var shape := (node as CollisionShape3D).shape as HeightMapShape3D
		if shape == null:
			continue
		var field := TerrainField.new()
		field.width = shape.map_width
		field.depth = shape.map_depth
		field.heights = shape.map_data
		field.to_world = (node as Node3D).global_transform
		field.from_world = field.to_world.affine_inverse()
		field.body = node.get_parent() as CollisionObject3D
		field.uv_lo = node.get_meta("uv_lo", Vector2.ZERO)
		field.uv_hi = node.get_meta("uv_hi", Vector2.ONE)
		for mi in terrain.find_children("*", "MeshInstance3D", true, false):
			var mat := (mi as MeshInstance3D).mesh.surface_get_material(0) as BaseMaterial3D
			if mat and mat.albedo_texture:
				field._albedo = mat.albedo_texture.get_image()
				if field._albedo.is_compressed():
					field._albedo.decompress()
				break
		return field
	return null


## The world-space rectangle (x, z) the field covers.
func bounds() -> Rect2:
	var a := to_world * Vector3(-(width - 1) * 0.5, 0.0, -(depth - 1) * 0.5)
	var b := to_world * Vector3((width - 1) * 0.5, 0.0, (depth - 1) * 0.5)
	return Rect2(Vector2(minf(a.x, b.x), minf(a.z, b.z)), Vector2(absf(b.x - a.x), absf(b.z - a.z)))


## The cell coordinates under world `xz`, or (-1, -1) off the field.
func cell_of(xz: Vector2) -> Vector2:
	var local := from_world * Vector3(xz.x, 0.0, xz.y)
	var cell := Vector2(local.x + (width - 1) * 0.5, local.z + (depth - 1) * 0.5)
	if cell.x < 0.0 or cell.y < 0.0 or cell.x > width - 1 or cell.y > depth - 1:
		return Vector2(-1, -1)
	return cell


## The ground's height at world `xz`, bilinear between the grid's points; NAN off the field.
func height_at(xz: Vector2) -> float:
	var cell := cell_of(xz)
	if cell.x < 0.0:
		return NAN
	var x0 := mini(int(cell.x), width - 2)
	var z0 := mini(int(cell.y), depth - 2)
	var f := cell - Vector2(x0, z0)
	var h00 := heights[z0 * width + x0]
	var h10 := heights[z0 * width + x0 + 1]
	var h01 := heights[(z0 + 1) * width + x0]
	var h11 := heights[(z0 + 1) * width + x0 + 1]
	var h := lerpf(lerpf(h00, h10, f.x), lerpf(h01, h11, f.x), f.y)
	return (to_world * Vector3(0.0, h, 0.0)).y


## The ground's up-facing normal at world `xz`, from the heights a step either side.
func normal_at(xz: Vector2, step := 0.5) -> Vector3:
	var dx := height_at(xz + Vector2(step, 0.0)) - height_at(xz - Vector2(step, 0.0))
	var dz := height_at(xz + Vector2(0.0, step)) - height_at(xz - Vector2(0.0, step))
	if is_nan(dx) or is_nan(dz):
		return Vector3.UP
	return Vector3(-dx, 2.0 * step, -dz).normalized()


## The colour map at world `xz` (sRGB, as stored), bilinear; black off the field.
func color_at(xz: Vector2) -> Color:
	var cell := cell_of(xz)
	if cell.x < 0.0 or _albedo == null:
		return Color.BLACK
	var size := Vector2(_albedo.get_width(), _albedo.get_height())
	var uv := uv_lo + (uv_hi - uv_lo) * cell / Vector2(width - 1, depth - 1)
	var p := uv * size - Vector2(0.5, 0.5)
	var x0 := clampi(int(floor(p.x)), 0, int(size.x) - 1)
	var z0 := clampi(int(floor(p.y)), 0, int(size.y) - 1)
	var x1 := mini(x0 + 1, int(size.x) - 1)
	var z1 := mini(z0 + 1, int(size.y) - 1)
	var f := p - Vector2(floor(p.x), floor(p.y))
	var top := _albedo.get_pixel(x0, z0).lerp(_albedo.get_pixel(x1, z0), f.x)
	var bottom := _albedo.get_pixel(x0, z1).lerp(_albedo.get_pixel(x1, z1), f.x)
	return top.lerp(bottom, f.y)
