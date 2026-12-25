extends Node3D
## Grass and stones over the terrain, laid at the start: grass on the green of its colour map,
## stones on the pale rock and the steeper slopes, neither in the sea nor under the maps'
## buildings. In square chunks, so each draws only near enough to be seen.

const LevelBake := preload("res://scripts/level_bake.gd")
const GRASS_SHADER := preload("res://shaders/grass.gdshader")

## The terrain to cover (with heightmap collision; see scripts/terrain_field.gd).
@export var terrain: Node3D
@export var water_level := -5.0
## Grass clumps per square metre where the ground is greenest.
@export var grass_density := 6.0
## Stones per hundred square metres where the ground is rockiest.
@export var stone_density := 30.0
@export var chunk_size := 16.0
## How far grass and stones draw, fading out over the last tenth.
@export var grass_range := 55.0
@export var stone_range := 120.0

const BLADES := 16
const BLADE_SEGMENTS := 3
const STONE_SHAPES := 4
## How far over the water the beach goes (shaders/terrain.gdshader's shingle), about: no grass there.
const BEACH := 0.85

var _field: TerrainField
var _blockers: Array[AABB] = []


func _ready() -> void:
	var t := Time.get_ticks_msec()
	var bake := LevelBake.of(self)
	var chunks: Array[Dictionary] = bake.chunks if bake else await _lay_when_ready()
	if Quality.low():
		# Grass is most of what a phone draws on the island: half as thick, and nearer.
		grass_range *= 0.6
		stone_range *= 0.6
	var grass := _grass_mesh()
	var grass_mat := ShaderMaterial.new()
	grass_mat.shader = GRASS_SHADER
	var stones: Array[Mesh] = []
	for i in STONE_SHAPES:
		stones.append(_stone_mesh(i))
	var stone_mat := StandardMaterial3D.new()
	stone_mat.vertex_color_use_as_albedo = true
	stone_mat.roughness = 0.9
	var laid := Vector2i.ZERO
	for chunk in chunks:
		if chunk.shape < 0:
			laid.x += _add_chunk(chunk, grass, grass_mat, grass_range)
		else:
			laid.y += _add_chunk(chunk, stones[chunk.shape], stone_mat, stone_range)
	print("GroundCover: %d grass clumps, %d stones in %d ms%s" % [laid.x, laid.y,
		Time.get_ticks_msec() - t, ", laid ahead" if bake else ""])


func _lay_when_ready() -> Array[Dictionary]:
	# The level's maps are loaded and their colliders in once physics has stepped.
	await get_tree().physics_frame
	await get_tree().physics_frame
	return lay()


## Where the grass and stones go, in chunks: each its `origin`, its `shape` (which stone, -1 for
## grass), its `instances` (see _packed), and how many of them a phone draws (`thin`).
func lay() -> Array[Dictionary]:
	var chunks: Array[Dictionary] = []
	_field = TerrainField.of(terrain) if terrain else null
	if _field == null:
		push_warning("GroundCover: no terrain heightmap to cover")
		return chunks
	_blockers.clear()
	_find_blockers()
	var rect := _field.bounds()
	var count := Vector2i(ceili(rect.size.x / chunk_size), ceili(rect.size.y / chunk_size))
	for cz in count.y:
		for cx in count.x:
			var chunk := Rect2(rect.position + Vector2(cx, cz) * chunk_size, Vector2.ONE * chunk_size)
			_lay_grass(chunk, cz * count.x + cx, chunks)
			_lay_stones(chunk, cz * count.x + cx, chunks)
	return chunks


## Where a map's geometry stands over the terrain: candidates there are checked with a ray.
func _find_blockers() -> void:
	for mi in get_parent().find_children("*", "MeshInstance3D", true, false):
		if mi.has_meta("is_sky_surface") or mi == self or is_ancestor_of(mi) or terrain.is_ancestor_of(mi):
			continue
		if not (mi as MeshInstance3D).get_layer_mask_value(2):
			continue  # goldsrc-godot draws the maps on layer 2
		_blockers.append((mi.global_transform * (mi as MeshInstance3D).get_aabb()).grow(0.3))


## False where something other than the terrain stands over `at` (on the ground).
func _open(at: Vector3) -> bool:
	var inside := false
	for box in _blockers:
		if at.x >= box.position.x and at.x <= box.end.x and at.z >= box.position.z and at.z <= box.end.z:
			inside = true
			break
	if not inside:
		return true
	var query := PhysicsRayQueryParameters3D.create(at + Vector3.UP * 30.0, at + Vector3.DOWN * 0.5)
	var hit := get_world_3d().direct_space_state.intersect_ray(query)
	return hit.is_empty() or hit.collider == _field.body or hit.position.y < at.y + 0.05


func _lay_grass(chunk: Rect2, seed: int, chunks: Array[Dictionary]) -> void:
	var rng := RandomNumberGenerator.new()
	rng.seed = seed * 7919 + 1
	var xforms: Array[Transform3D] = []
	var customs: Array[Color] = []
	var tries := int(chunk.get_area() * grass_density)
	var thin := 0  # the first half of the tries: as thick as half the density would lay it
	for i in tries:
		if i == tries / 2:
			thin = xforms.size()
		var xz := chunk.position + Vector2(rng.randf(), rng.randf()) * chunk.size
		var h := _field.height_at(xz)
		if is_nan(h) or h < water_level + BEACH + rng.randf_range(-0.15, 0.4):
			continue
		var n := _field.normal_at(xz)
		if n.y < 0.82:
			continue
		var c := _field.color_at(xz)
		# Green over red and blue: grass; pale and grey: rock.
		var green := clampf((c.g - maxf(c.r, c.b)) * 6.0 + 0.2, 0.0, 1.0)
		if rng.randf() > green:
			continue
		var at := Vector3(xz.x, h, xz.y)
		if not _open(at):
			continue
		var up := n.slerp(Vector3.UP, 0.5)
		var basis := Basis(Quaternion(Vector3.UP, up)) * Basis(Vector3.UP, rng.randf() * TAU)
		var s := rng.randf_range(0.7, 1.3)
		xforms.append(Transform3D(basis.scaled(Vector3(s, s * rng.randf_range(0.8, 1.3), s)), at - up * 0.02))
		# The turf's colour, with some of the colour map's, halved for the shader to double.
		var tint := c.lerp(Color(0.5, 0.55, 0.32), 0.7) * 0.5
		customs.append(Color(tint.r, tint.g, tint.b, rng.randf()))
	if not xforms.is_empty():
		chunks.append(_packed(chunk, -1, xforms, customs, thin))


func _lay_stones(chunk: Rect2, seed: int, chunks: Array[Dictionary]) -> void:
	var rng := RandomNumberGenerator.new()
	rng.seed = seed * 104729 + 3
	var per_shape: Array = []
	for i in STONE_SHAPES:
		per_shape.append([[], []])
	var tries := int(chunk.get_area() * stone_density / 100.0 * 4.0)
	for i in tries:
		var xz := chunk.position + Vector2(rng.randf(), rng.randf()) * chunk.size
		var h := _field.height_at(xz)
		if is_nan(h) or h < water_level - 0.5:
			continue
		var n := _field.normal_at(xz)
		var c := _field.color_at(xz)
		# Pale, grey ground and steep ground: rock.
		# Rock shows where the colour map is not green, the paler the more; and on the steep.
		var bare := 1.0 - clampf((c.g - maxf(c.r, c.b)) * 6.0 + 0.2, 0.0, 1.0)
		var pale := clampf((c.get_luminance() - 0.35) * 2.5, 0.0, 1.0)
		var steep := clampf((0.9 - n.y) * 4.0, 0.0, 1.0)
		if rng.randf() > maxf(bare * pale, steep) * 0.25:
			continue
		var at := Vector3(xz.x, h, xz.y)
		if not _open(at):
			continue
		var s := rng.randf_range(0.12, 0.45) * (1.0 + 1.5 * steep * rng.randf())
		var basis := Basis(Quaternion(Vector3.UP, n)) * Basis(Vector3.UP, rng.randf() * TAU)
		basis = basis.scaled(Vector3(s, s * rng.randf_range(0.5, 0.9), s * rng.randf_range(0.8, 1.2)))
		var k := rng.randi() % STONE_SHAPES
		per_shape[k][0].append(Transform3D(basis, at - n * s * 0.25))
		var tone := rng.randf_range(0.8, 1.05)
		per_shape[k][1].append(c.lerp(Color(0.47, 0.46, 0.42), 0.8) * Color(tone, tone, tone))
	for k in STONE_SHAPES:
		if not per_shape[k][0].is_empty():
			chunks.append(_packed(chunk, k, per_shape[k][0], per_shape[k][1], per_shape[k][0].size()))


## A chunk's instances as MultiMesh.buffer holds them, each transform's rows, then its colour (a
## stone's) or custom data (the grass's): an image a row to an instance, in half floats, which halve
## the browser's download and, near the chunk's origin, are good to a few millimetres.
func _packed(chunk: Rect2, shape: int, xforms: Array, colors: Array, thin: int) -> Dictionary:
	var centre := chunk.get_center()
	var origin := Vector3(centre.x, xforms[0].origin.y, centre.y)
	var buffer := PackedFloat32Array()
	buffer.resize(xforms.size() * 16)
	for i in xforms.size():
		var basis: Basis = xforms[i].basis
		var at: Vector3 = xforms[i].origin - origin
		var color: Color = colors[i]
		var k := i * 16
		for row in 3:
			buffer[k + row * 4] = basis.x[row]
			buffer[k + row * 4 + 1] = basis.y[row]
			buffer[k + row * 4 + 2] = basis.z[row]
			buffer[k + row * 4 + 3] = at[row]
		for c in 4:
			buffer[k + 12 + c] = color[c]
	var instances := Image.create_from_data(4, xforms.size(), false, Image.FORMAT_RGBAF, buffer.to_byte_array())
	instances.convert(Image.FORMAT_RGBAH)
	return {"origin": origin, "shape": shape, "instances": instances.get_data(), "thin": thin}


## Draws `chunk` (see lay). Returns how many it draws.
func _add_chunk(chunk: Dictionary, mesh: Mesh, material: Material, range_end: float) -> int:
	var grass: bool = chunk.shape < 0
	var count: int = chunk.thin if Quality.low() else chunk.instances.size() / 32
	if count == 0:
		return 0
	var buffer := Image.create_from_data(4, count, false, Image.FORMAT_RGBAH, chunk.instances.slice(0, count * 32))
	buffer.convert(Image.FORMAT_RGBAF)
	var mm := MultiMesh.new()
	mm.transform_format = MultiMesh.TRANSFORM_3D
	mm.use_custom_data = grass
	mm.use_colors = not grass
	mm.mesh = mesh
	mm.instance_count = count
	mm.buffer = buffer.get_data().to_float32_array()
	var mmi := MultiMeshInstance3D.new()
	mmi.multimesh = mm
	mmi.position = chunk.origin
	mmi.material_override = material
	mmi.visibility_range_end = range_end
	mmi.visibility_range_end_margin = range_end * 0.1
	mmi.visibility_range_fade_mode = GeometryInstance3D.VISIBILITY_RANGE_FADE_SELF
	if grass:
		mmi.cast_shadow = GeometryInstance3D.SHADOW_CASTING_SETTING_OFF
	add_child(mmi)
	return count


## One clump: blades leaning out from its middle, each a tapering strip a few segments tall.
## UV.y runs root to tip, for the shader's bend and colour.
func _grass_mesh() -> Mesh:
	var rng := RandomNumberGenerator.new()
	rng.seed = 17
	var st := SurfaceTool.new()
	st.begin(Mesh.PRIMITIVE_TRIANGLES)
	for b in BLADES:
		var at := Vector2.from_angle(rng.randf() * TAU) * sqrt(rng.randf()) * 0.3
		var facing := rng.randf() * TAU
		var height := rng.randf_range(0.18, 0.42)
		var width := rng.randf_range(0.012, 0.02)
		var lean := Vector2.from_angle(rng.randf() * TAU) * rng.randf_range(0.03, 0.12) + at * 0.4
		var side := Vector3(cos(facing), 0.0, sin(facing)) * width
		var normal := Vector3(-sin(facing), 0.3, cos(facing)).normalized()
		var rows: Array = []
		for r in BLADE_SEGMENTS + 1:
			var t := float(r) / BLADE_SEGMENTS
			var mid := Vector3(at.x + lean.x * t * t, height * t, at.y + lean.y * t * t)
			var half := side * minf(0.3 + 2.8 * t, 1.0 - t * 0.9)  # narrow at the root, then tapering
			rows.append([mid - half, mid + half, t])
		for r in BLADE_SEGMENTS:
			var a: Array = rows[r]
			var c: Array = rows[r + 1]
			for v in [[a[0], a[2]], [c[0], c[2]], [a[1], a[2]], [a[1], a[2]], [c[0], c[2]], [c[1], c[2]]]:
				st.set_normal(normal)
				st.set_uv(Vector2(0.0, v[1]))
				st.add_vertex(v[0])
	return st.commit()


## A low stone: an icosphere pushed in and out by noise, flat-faced.
func _stone_mesh(variant: int) -> Mesh:
	var noise := FastNoiseLite.new()
	noise.seed = variant * 31 + 5
	noise.frequency = 1.6
	var sphere := SphereMesh.new()
	sphere.radial_segments = 10
	sphere.rings = 6
	var arrays := sphere.get_mesh_arrays()
	var verts: PackedVector3Array = arrays[Mesh.ARRAY_VERTEX]
	var indices: PackedInt32Array = arrays[Mesh.ARRAY_INDEX]
	var st := SurfaceTool.new()
	st.begin(Mesh.PRIMITIVE_TRIANGLES)
	for i in indices:
		var v := verts[i].normalized()
		var r := 0.5 * (1.0 + 0.35 * noise.get_noise_3dv(v))
		var p := v * r
		p.y = maxf(p.y, -0.15)
		st.add_vertex(p)
	st.generate_normals()
	return st.commit()
