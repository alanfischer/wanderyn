extends Node3D
## Grass and stones over the terrain, laid at the start: grass on the green of its colour map,
## stones on the pale rock and the steeper slopes, neither in the sea nor under the maps'
## buildings. In square chunks, so each draws only near enough to be seen. Here and there on the rock
## and the beach a boulder, solid, with stones broken off round it, kept away from where the story's
## people walk: they go straight from point to point, and would walk into it. Heather grows in drifts
## where the grass gives out, and driftwood lies along the beach. The path (scripts/trail.gd) is bare.

const LevelBake := preload("res://scripts/level_bake.gd")
const GRASS_SHADER := preload("res://shaders/grass.gdshader")
const ROCK_SHADER := preload("res://shaders/rock.gdshader")
const TerrainLook := preload("res://scripts/terrain_look.gd")

## The terrain to cover (with heightmap collision; see scripts/terrain_field.gd).
@export var terrain: Node3D
@export var water_level := -5.0
## Grass clumps per square metre where the ground is greenest.
@export var grass_density := 6.0
## Stones per hundred square metres where the ground is rockiest.
@export var stone_density := 30.0
## Boulders per thousand square metres of rock and beach.
@export var boulder_density := 7.0
## Heather bushes per square metre in the thick of a drift, and logs per thousand of beach.
@export var heather_density := 0.8
@export var driftwood_density := 14.0
@export var chunk_size := 16.0
## How far grass and stones draw, fading out over the last tenth.
@export var grass_range := 55.0
@export var stone_range := 120.0
@export var heather_range := 60.0

const BLADES := 16
const BLADE_SEGMENTS := 3
const STONE_SHAPES := 4
## The boulders' shapes come after the stones' in a chunk's `shape`.
const BOULDER_SHAPES := 3
## And after those the heather's and the driftwood's.
const HEATHER := STONE_SHAPES + BOULDER_SHAPES
const HEATHER_SHAPES := 2
const LOG := HEATHER + HEATHER_SHAPES
const LOG_SHAPES := 3
const SPRIGS := 220
## Metres clear of a boulder: along the story's walks, and round whoever and whatever the map places.
const WALK_CLEAR := 5.0
const PLACE_CLEAR := 6.0
## How far over the water the beach goes (shaders/terrain.gdshader's shingle), about: no grass there.
const BEACH := 0.85

var _field: TerrainField
var _blockers: Array[AABB] = []
var _walks: Array[PackedVector2Array] = []
var _places := PackedVector2Array()


func _ready() -> void:
	var t := Time.get_ticks_msec()
	var bake := LevelBake.of(self)
	var chunks: Array[Dictionary] = bake.chunks if bake else await _lay_when_ready()
	if Quality.low():
		# Grass is most of what a phone draws on the island: half as thick, and nearer.
		grass_range *= 0.6
		stone_range *= 0.6
		heather_range *= 0.6
	var grass := _grass_mesh()
	var grass_mat := ShaderMaterial.new()
	var quick: Array[String] = []
	var blades: Array[String] = ["GRASS_BLADES"]
	if VR.active:
		quick.append("GROUND_QUICK")
		blades.append("GROUND_QUICK")
	grass_mat.shader = TerrainLook.with_defines(GRASS_SHADER, blades)
	var stones: Array[Mesh] = []
	for i in STONE_SHAPES + BOULDER_SHAPES:
		stones.append(_stone_mesh(i, 10 if i < STONE_SHAPES else 24))
	var stone_mat := _rock_material(0.9, 0.0, 0.02)
	var boulder_mat := _rock_material(2.2, 0.8, 0.25)
	for i in HEATHER_SHAPES:
		stones.append(_heather_mesh(i))
	for i in LOG_SHAPES:
		stones.append(_log_mesh(i))
	var heather_mat := ShaderMaterial.new()
	heather_mat.shader = TerrainLook.with_defines(GRASS_SHADER, quick)
	heather_mat.set_shader_parameter("root_color", Color(0.2, 0.17, 0.12))
	heather_mat.set_shader_parameter("tip_color", Color(0.4, 0.42, 0.26))
	heather_mat.set_shader_parameter("sway", 0.012)
	var log_mat := StandardMaterial3D.new()
	log_mat.albedo_texture = HdTextures.stand_in("roughWood")
	if log_mat.albedo_texture == null:
		log_mat.albedo_texture = load("res://assets/textures/roughWood.bmp")
	log_mat.albedo_color = Color(0.72, 0.74, 0.82)  # bleached
	log_mat.vertex_color_use_as_albedo = true
	log_mat.roughness = 0.95
	log_mat.metallic_specular = 0.2
	var laid := Vector3i.ZERO
	var grown := Vector2i.ZERO
	for chunk in chunks:
		if chunk.shape < 0:
			laid.x += _add_chunk(chunk, grass, grass_mat, grass_range)
		elif chunk.shape < STONE_SHAPES:
			laid.y += _add_chunk(chunk, stones[chunk.shape], stone_mat, stone_range)
		elif chunk.shape >= LOG:
			grown.y += _add_chunk(chunk, stones[chunk.shape], log_mat, stone_range)
		elif chunk.shape >= HEATHER:
			grown.x += _add_chunk(chunk, stones[chunk.shape], heather_mat, heather_range)
		else:
			laid.z += _add_chunk(chunk, stones[chunk.shape], boulder_mat, 0.0)
			_make_solid(chunk, stones[chunk.shape])
	print("GroundCover: %d grass clumps, %d heather, %d stones, %d boulders, %d logs in %d ms%s" % [
		laid.x, grown.x, laid.y, laid.z, grown.y,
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
	_find_walks()
	var rect := _field.bounds()
	var count := Vector2i(ceili(rect.size.x / chunk_size), ceili(rect.size.y / chunk_size))
	for cz in count.y:
		for cx in count.x:
			var chunk := Rect2(rect.position + Vector2(cx, cz) * chunk_size, Vector2.ONE * chunk_size)
			_lay_grass(chunk, cz * count.x + cx, chunks)
			_lay_stones(chunk, cz * count.x + cx, chunks)
			_lay_heather(chunk, cz * count.x + cx, chunks)
			_lay_driftwood(chunk, cz * count.x + cx, chunks)
	return chunks


## Where a map's geometry stands over the terrain: candidates there are checked with a ray.
func _find_blockers() -> void:
	for mi in get_parent().find_children("*", "MeshInstance3D", true, false):
		if mi.has_meta("is_sky_surface") or mi == self or is_ancestor_of(mi) or terrain.is_ancestor_of(mi):
			continue
		if not (mi as MeshInstance3D).get_layer_mask_value(2):
			continue  # goldsrc-godot draws the maps on layer 2
		_blockers.append((mi.global_transform * (mi as MeshInstance3D).get_aabb()).grow(0.3))


## The story's walks, each person's from where they stand through their points in turn, and all the
## places the map puts someone or something.
func _find_walks() -> void:
	_walks.clear()
	_places.clear()
	var level := get_parent()
	for node in level.get_children():
		if node is PhysicsBody3D and node != terrain:
			_places.append(Vector2(node.global_position.x, node.global_position.z))
	var points: Dictionary = level.get("story_points") if level.get("story_points") else {}
	var soldiers: Dictionary = level.get("soldiers") if level.get("soldiers") else {}
	for who in soldiers:
		var walk := PackedVector2Array([Vector2(soldiers[who].global_position.x, soldiers[who].global_position.z)])
		for i in range(1, 10):
			var point: Node3D = points.get("%s_%d" % [who, i])
			if point:
				walk.append(Vector2(point.global_position.x, point.global_position.z))
		_walks.append(walk)
	for key in points:
		_places.append(Vector2(points[key].global_position.x, points[key].global_position.z))


## Whether a boulder `radius` across may lie at `xz`: off the walks, and from everyone's places.
func _out_of_the_way(xz: Vector2, radius: float) -> bool:
	for place in _places:
		if place.distance_to(xz) < PLACE_CLEAR + radius:
			return false
	for walk in _walks:
		for i in walk.size() - 1:
			if Geometry2D.get_closest_point_to_segment(xz, walk[i], walk[i + 1]).distance_to(xz) < WALK_CLEAR + radius:
				return false
	return true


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
		if rng.randf() > green or rng.randf() < _worn(xz) * 1.6:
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
	for i in STONE_SHAPES + BOULDER_SHAPES:
		per_shape.append([[], []])
	var tries := int(chunk.get_area() * stone_density / 100.0 * 4.0)
	for i in tries:
		var xz := chunk.position + Vector2(rng.randf(), rng.randf()) * chunk.size
		if rng.randf() < _rockiness(xz) * 0.25:
			_lay_stone(rng, xz, rng.randf_range(0.1, 0.42) * (1.0 + 0.8 * rng.randf() * rng.randf()), per_shape)
	# From a stream of its own, for the stones to lie the same with more of them or fewer.
	rng.seed = seed * 15485863 + 11
	tries = int(chunk.get_area() * boulder_density / 1000.0 * 4.0 + rng.randf())
	for i in tries:
		var xz := chunk.position + Vector2(rng.randf(), rng.randf()) * chunk.size
		var size := lerpf(0.9, 2.8, pow(rng.randf(), 1.7))
		if rng.randf() > _rockiness(xz) * 0.25 or not _out_of_the_way(xz, size * 0.5):
			continue
		if not _lay_stone(rng, xz, size, per_shape, true):
			continue
		for k in rng.randi_range(3, 8):
			var out := Vector2.from_angle(rng.randf() * TAU) * size * rng.randf_range(0.55, 1.3)
			_lay_stone(rng, xz + out, size * rng.randf_range(0.08, 0.28), per_shape)
	for k in per_shape.size():
		if not per_shape[k][0].is_empty():
			chunks.append(_packed(chunk, k, per_shape[k][0], per_shape[k][1], per_shape[k][0].size()))


func _worn(xz: Vector2) -> float:
	return Trail.worn_at(xz, _field.bounds())


## Heather: in drifts, where the ground is neither thick turf nor bare rock, clear of the path.
func _lay_heather(chunk: Rect2, seed: int, chunks: Array[Dictionary]) -> void:
	var rng := RandomNumberGenerator.new()
	rng.seed = seed * 32452843 + 5
	var drifts := FastNoiseLite.new()
	drifts.seed = 21
	drifts.frequency = 0.035
	drifts.fractal_octaves = 2
	var per_shape: Array = []
	for i in HEATHER_SHAPES:
		per_shape.append([[], []])
	for i in int(chunk.get_area() * heather_density):
		var xz := chunk.position + Vector2(rng.randf(), rng.randf()) * chunk.size
		var h := _field.height_at(xz)
		if is_nan(h) or h < water_level + BEACH + 0.8:
			continue
		var c := _field.color_at(xz)
		var green := clampf((c.g - maxf(c.r, c.b)) * 6.0 + 0.2, 0.0, 1.0)
		var bare := 1.0 - green
		var here := smoothstep(0.05, 0.4, drifts.get_noise_2dv(xz)) * (1.0 - 0.75 * absf(green - 0.45) / 0.55)
		here *= 1.0 - 0.6 * bare * clampf((c.get_luminance() - 0.4) * 3.0, 0.0, 1.0)
		if rng.randf() > here or _worn(xz) > 0.02:
			continue
		var at := Vector3(xz.x, h, xz.y)
		if not _open(at):
			continue
		var up := _field.normal_at(xz).slerp(Vector3.UP, 0.4)
		var s := rng.randf_range(0.6, 1.25)
		var basis := Basis(Quaternion(Vector3.UP, up)) * Basis(Vector3.UP, rng.randf() * TAU)
		var k := rng.randi() % HEATHER_SHAPES
		per_shape[k][0].append(Transform3D(basis.scaled(Vector3(s, s * rng.randf_range(0.75, 1.1), s)), at - up * 0.04))
		var tone := rng.randf_range(0.4, 0.58)
		per_shape[k][1].append(Color(tone, tone * rng.randf_range(0.92, 1.05), tone * 0.95, rng.randf()))
	for k in HEATHER_SHAPES:
		if not per_shape[k][0].is_empty():
			var xforms: Array = per_shape[k][0]
			chunks.append(_packed(chunk, HEATHER + k, xforms, per_shape[k][1], xforms.size() / 2))


## Logs the sea has left along the top of the beach, lying about along it.
func _lay_driftwood(chunk: Rect2, seed: int, chunks: Array[Dictionary]) -> void:
	var rng := RandomNumberGenerator.new()
	rng.seed = seed * 49979687 + 7
	for i in int(chunk.get_area() * driftwood_density / 1000.0 + rng.randf()):
		var xz := chunk.position + Vector2(rng.randf(), rng.randf()) * chunk.size
		var h := _field.height_at(xz)
		if is_nan(h) or h < water_level + 0.2 or h > water_level + 0.75:
			continue
		var n := _field.normal_at(xz, 1.2)
		var along := n.cross(Vector3.UP)
		if along.length() < 0.05 or not _open(Vector3(xz.x, h, xz.y)):
			continue
		along = along.normalized().rotated(n, rng.randf_range(-0.5, 0.5))
		var s := rng.randf_range(0.6, 1.3)
		var basis := Basis(along, n, along.cross(n)).scaled_local(Vector3(s, s, s))
		var tone := rng.randf_range(0.8, 1.1)
		chunks.append(_packed(chunk, LOG + rng.randi() % LOG_SHAPES, [Transform3D(basis, Vector3(xz.x, h, xz.y) + n * 0.03 * s)],
			[Color(tone, tone, tone)], 1))


## How far rock shows at world `xz`, 0 to 1: where the colour map is not green, the paler the more;
## on the steep; and some on the beach. None under the sea.
func _rockiness(xz: Vector2) -> float:
	var h := _field.height_at(xz)
	if is_nan(h) or h < water_level - 0.5:
		return 0.0
	var c := _field.color_at(xz)
	var bare := 1.0 - clampf((c.g - maxf(c.r, c.b)) * 6.0 + 0.2, 0.0, 1.0)
	var pale := clampf((c.get_luminance() - 0.35) * 2.5, 0.0, 1.0)
	var steep := clampf((0.9 - _field.normal_at(xz).y) * 4.0, 0.0, 1.0)
	var beach := 0.4 if h < water_level + BEACH else 0.0
	return maxf(maxf(bare * pale, steep), beach)


## Lays a stone `size` metres across at world `xz`, sunk into the ground; false where there is no
## room for it.
func _lay_stone(rng: RandomNumberGenerator, xz: Vector2, size: float, per_shape: Array, boulder := false) -> bool:
	var h := _field.height_at(xz)
	if is_nan(h) or _worn(xz) > 0.3 or not _open(Vector3(xz.x, h, xz.y)):
		return false
	if boulder:
		for i in 6:
			var rim := xz + Vector2.from_angle(TAU * i / 6.0) * size * 0.7
			var rim_h := _field.height_at(rim)
			if is_nan(rim_h) or not _open(Vector3(rim.x, rim_h, rim.y)):
				return false
	var n := _field.normal_at(xz).slerp(Vector3.UP, 0.4 if boulder else 0.0)
	var basis := Basis(Quaternion(Vector3.UP, n)) * Basis(Vector3.UP, rng.randf() * TAU)
	basis = basis.scaled_local(Vector3(size, size * rng.randf_range(0.65, 0.95), size * rng.randf_range(0.75, 1.1)))
	var k := rng.randi() % BOULDER_SHAPES + STONE_SHAPES if boulder else rng.randi() % STONE_SHAPES
	per_shape[k][0].append(Transform3D(basis, Vector3(xz.x, h, xz.y) + n * size * rng.randf_range(0.02, 0.14)))
	var tone := rng.randf_range(0.95, 1.35)  # as the pale ground under them lightens the same rock
	per_shape[k][1].append(Color(tone, tone * rng.randf_range(0.96, 1.0), tone * rng.randf_range(0.9, 1.0)))
	return true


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
	var swaying: bool = grass or (chunk.shape >= HEATHER and chunk.shape < LOG)
	var count: int = chunk.thin if Quality.low() else chunk.instances.size() / 32
	if count == 0:
		return 0
	var buffer := Image.create_from_data(4, count, false, Image.FORMAT_RGBAH, chunk.instances.slice(0, count * 32))
	buffer.convert(Image.FORMAT_RGBAF)
	var mm := MultiMesh.new()
	mm.transform_format = MultiMesh.TRANSFORM_3D
	mm.use_custom_data = swaying
	mm.use_colors = not swaying
	mm.mesh = mesh
	mm.instance_count = count
	mm.buffer = buffer.get_data().to_float32_array()
	var mmi := MultiMeshInstance3D.new()
	mmi.multimesh = mm
	mmi.position = chunk.origin
	mmi.material_override = material
	if range_end > 0.0:  # boulders draw from anywhere
		mmi.visibility_range_end = range_end
		mmi.visibility_range_end_margin = range_end * 0.1
		mmi.visibility_range_fade_mode = GeometryInstance3D.VISIBILITY_RANGE_FADE_SELF
	if swaying:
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


## A heather bush: a lumpy mound of leaves with short fine sprigs standing thick all over it, about half
## of them in flower. They take their light from the mound, so the bush shades as one thing.
func _heather_mesh(variant: int) -> Mesh:
	var rng := RandomNumberGenerator.new()
	rng.seed = 301 + variant
	var noise := FastNoiseLite.new()
	noise.seed = 301 + variant
	noise.frequency = 2.2
	# The mound's face straight up from (or, at its rim, beside) a point of the unit disc.
	var face := func(on: Vector2) -> Vector3:
		var lump := 1.0 + 0.35 * noise.get_noise_2dv(on)
		return Vector3(on.x * 0.44 * lump, 0.27 * sqrt(maxf(1.0 - on.length_squared(), 0.0)) * lump, on.y * 0.44 * lump)
	var st := SurfaceTool.new()
	st.begin(Mesh.PRIMITIVE_TRIANGLES)
	const ROUND := 10
	const RINGS := 4
	for r in RINGS:
		for k in ROUND:
			var corners: Array[Vector3] = []
			for c: Vector2i in [Vector2i(r, k), Vector2i(r + 1, k), Vector2i(r, k + 1), Vector2i(r + 1, k + 1)]:
				corners.append(face.call(Vector2.from_angle(TAU * c.y / ROUND) * sin(PI * 0.5 * c.x / RINGS)) * 0.92)
			for c in [0, 1, 2, 2, 1, 3]:
				st.set_normal((corners[c] + Vector3.UP * 0.1).normalized())
				st.set_uv(Vector2(-1.0, clampf(corners[c].y * 7.0, 0.0, 1.0)))  # leaves: the shader's
				st.add_vertex(corners[c])
	for i in SPRIGS:
		# As thick on its sides as on its top.
		var y := 1.0 - (i + 0.5) / SPRIGS
		var on := Vector2.from_angle(i * 2.399963) * sqrt(1.0 - y * y)
		var root: Vector3 = face.call(on) * 0.96
		var normal := (root + Vector3.UP * 0.1).normalized()
		var up := (Vector3.UP + Vector3(on.x, 0.0, on.y) * 0.8 * on.length()
			+ Vector3(rng.randf_range(-0.3, 0.3), 0.0, rng.randf_range(-0.3, 0.3))).normalized()
		var tip := root + up * rng.randf_range(0.08, 0.17)
		var mid := root.lerp(tip, 0.55)
		var side := Vector3.RIGHT.rotated(Vector3.UP, rng.randf() * TAU) * rng.randf_range(0.012, 0.021)
		var flower := rng.randf_range(0.6, 1.0) if noise.get_noise_2dv(on * 2.0) + rng.randf_range(-0.5, 0.5) > 0.0 else 0.0
		for v in [[root, 0.4], [mid - side, 0.7], [mid + side, 0.7], [mid + side, 0.7], [mid - side, 0.7], [tip, 1.0]]:
			st.set_normal(normal)
			st.set_uv(Vector2(flower, v[1]))
			st.add_vertex(v[0])
	return st.commit()


## A length of driftwood along x, two or three metres, bent, worn thin at one end, a stub or two of
## branches on it.
func _log_mesh(variant: int) -> Mesh:
	var rng := RandomNumberGenerator.new()
	rng.seed = 77 + variant * 13
	var st := SurfaceTool.new()
	st.begin(Mesh.PRIMITIVE_TRIANGLES)
	var length := rng.randf_range(1.8, 3.2)
	var bend := Vector3(0.0, rng.randf_range(0.02, 0.08), rng.randf_range(-0.25, 0.25))
	var thick := rng.randf_range(0.12, 0.18)
	_limb(st, func(t: float) -> Vector3: return Vector3((t - 0.5) * length, 0.0, 0.0) + bend * sin(t * PI),
		thick, thick * 0.45, 9)
	for i in 1 + variant % 3:
		var t := rng.randf_range(0.25, 0.8)
		var from := Vector3((t - 0.5) * length, 0.0, 0.0) + bend * sin(t * PI)
		var to := from + Vector3(rng.randf_range(0.1, 0.35), rng.randf_range(0.1, 0.32), rng.randf_range(-0.35, 0.35))
		_limb(st, func(u: float) -> Vector3: return from.lerp(to, u), thick * 0.4, thick * 0.15, 3)
	st.generate_normals()
	return st.commit()


func _limb(st: SurfaceTool, at: Callable, from_radius: float, to_radius: float, steps: int) -> void:
	const SIDES := 7
	var point := func(i: int, k: int) -> Array:
		var t := float(i) / steps
		var ahead: Vector3 = (at.call(minf(t + 0.05, 1.0)) - at.call(maxf(t - 0.05, 0.0))).normalized()
		var across := ahead.cross(Vector3.UP if absf(ahead.y) < 0.9 else Vector3.RIGHT).normalized()
		var round := across.rotated(ahead, TAU * k / SIDES)
		var r := lerpf(from_radius, to_radius, t) * (1.0 + 0.12 * sin(k * 2.1 + i * 1.7))
		if i == 0 or i == steps:
			r *= 0.7
		return [at.call(t) + round * r, Vector2(t * steps * 0.25, float(k) / SIDES)]
	st.set_smooth_group(0)
	for i in steps:
		for k in SIDES:
			var a: Array = point.call(i, k)
			var b: Array = point.call(i, k + 1)
			var c: Array = point.call(i + 1, k)
			var d: Array = point.call(i + 1, k + 1)
			for v in [a, c, b, b, c, d]:
				st.set_uv(v[1])
				st.add_vertex(v[0])
	for end in [0, steps]:
		for k in SIDES:
			var rim: Array = [point.call(end, k), point.call(end, k + 1)]
			if end != 0:
				rim.reverse()
			for v in [[at.call(float(end) / steps), Vector2(0.1, 0.5)], rim[0], rim[1]]:
				st.set_uv(v[1] * 0.3)
				st.add_vertex(v[0])


func _rock_material(tile: float, moss: float, buried: float) -> ShaderMaterial:
	var material := ShaderMaterial.new()
	TerrainLook.set_ground(material, ROCK_SHADER, water_level)
	material.set_shader_parameter("tile", tile)
	material.set_shader_parameter("moss", moss)
	material.set_shader_parameter("buried", buried)
	return material


## Boulders are walked into and climbed on: each a convex hull of its mesh, in one body a chunk.
func _make_solid(chunk: Dictionary, mesh: Mesh) -> void:
	var buffer := Image.create_from_data(4, chunk.instances.size() / 32, false, Image.FORMAT_RGBAH, chunk.instances)
	buffer.convert(Image.FORMAT_RGBAF)
	var rows := buffer.get_data().to_float32_array()
	var hull := (mesh.create_convex_shape(true, true) as ConvexPolygonShape3D).points
	var body := StaticBody3D.new()
	body.name = "Boulders"
	body.position = chunk.origin
	for i in rows.size() / 16:
		var o := i * 16
		var to := Transform3D(Vector3(rows[o], rows[o + 4], rows[o + 8]), Vector3(rows[o + 1], rows[o + 5], rows[o + 9]),
			Vector3(rows[o + 2], rows[o + 6], rows[o + 10]), Vector3(rows[o + 3], rows[o + 7], rows[o + 11]))
		# Its size goes into its points: a scaled shape is not every physics engine's to take.
		var points := PackedVector3Array()
		for p in hull:
			points.append(to.basis * p)
		var shape := CollisionShape3D.new()
		shape.shape = ConvexPolygonShape3D.new()
		shape.shape.points = points
		shape.position = to.origin
		body.add_child(shape)
	add_child(body)


## A stone about a metre across: a ball cut by a dozen planes, as rock splits along flat faces, the
## edges between them worn round, and roughened by noise.
func _stone_mesh(variant: int, detail: int) -> Mesh:
	var rng := RandomNumberGenerator.new()
	rng.seed = variant * 31 + 5
	var noise := FastNoiseLite.new()
	noise.seed = variant * 31 + 5
	noise.frequency = 1.4
	noise.fractal_octaves = 3
	var cuts: Array[Plane] = []
	for i in 13:
		var y := 1.0 - 2.0 * (i + 0.5) / 13.0
		var out := Vector2.from_angle(i * 2.399963 + rng.randf_range(-0.4, 0.4)) * sqrt(1.0 - y * y)
		cuts.append(Plane(Vector3(out.x, y + rng.randf_range(-0.25, 0.25), out.y).normalized(), rng.randf_range(0.36, 0.52)))
	var sphere := SphereMesh.new()
	sphere.radial_segments = detail
	sphere.rings = detail / 2
	var arrays := sphere.get_mesh_arrays()
	var verts: PackedVector3Array = arrays[Mesh.ARRAY_VERTEX]
	var normals: PackedVector3Array = arrays[Mesh.ARRAY_NORMAL]
	var place := func(v: Vector3) -> Vector3:
		# The nearest cut along v, its edge with the next blended.
		var sum := 0.0
		for cut in cuts:
			var toward := cut.normal.dot(v)
			if toward > 0.05:
				sum += pow(toward / cut.d, 14.0)
		return v * pow(sum, -1.0 / 14.0) * (1.0 + 0.09 * noise.get_noise_3dv(v * 1.5))
	for i in verts.size():
		var v := verts[i].normalized()
		var across := v.cross(Vector3.UP if absf(v.y) < 0.9 else Vector3.RIGHT).normalized() * 0.06
		var along := v.cross(across).normalized() * 0.06
		var a: Vector3 = place.call((v + across).normalized()) - place.call((v - across).normalized())
		var b: Vector3 = place.call((v + along).normalized()) - place.call((v - along).normalized())
		var n := a.cross(b).normalized()
		normals[i] = n if n.dot(v) > 0.0 else -n
		verts[i] = place.call(v)
	arrays[Mesh.ARRAY_VERTEX] = verts
	arrays[Mesh.ARRAY_NORMAL] = normals
	arrays[Mesh.ARRAY_TANGENT] = null
	var mesh := ArrayMesh.new()
	mesh.add_surface_from_arrays(Mesh.PRIMITIVE_TRIANGLES, arrays)
	return mesh
