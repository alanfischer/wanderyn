class_name Rubble
extends RefCounted
## Fallen stone at the walls' feet, on the desktop (Surfaces.enabled): broken bits of each wall, in
## its own texture, lying where a floor meets it (the map's inside corners, GoldSrcEdges) and where
## it stands in the island's ground. Clustered, as a wall sheds in places and not evenly, and none
## on wood, metal or glass, which do not crumble. No collision: the player walks through it.

## Map textures that shed rubble: masonry and rock.
const SHEDS := ["bricks", "rockWall", "crumblyRockWall", "trainStone", "crumblyFloor"]
## Stones per metre of wall foot, where a cluster is.
const DENSITY := 3.2
## Heaps of fallen stone per metre of wall foot, where the wall sheds most.
const PILES := 0.3
const SHAPES := 5

static var _shapes: Array[Mesh] = []


## The rubble along `map_root`'s walls (after Surfaces.apply_map, which finds the corners), as
## MultiMeshInstance3Ds under a new node added to `parent`. `ground` is the terrain, or null.
static func scatter(parent: Node3D, map_root: Node, ground: TerrainField, water_level := -INF) -> Node3D:
	if not map_root.has_meta("goldsrc_edges"):
		return null
	var t := Time.get_ticks_msec()
	if _shapes.is_empty():
		for i in SHAPES:
			_shapes.append(_shape(i))
	var textures := _map_textures(map_root)
	var by_texture := {}  # texture -> per shape [[xforms], [colours]]
	var rng := RandomNumberGenerator.new()
	rng.seed = 1301
	var cluster := FastNoiseLite.new()
	cluster.seed = 77
	cluster.frequency = 0.35
	var info: Dictionary = map_root.get_meta("goldsrc_edges")
	var a: PackedVector3Array = info.a
	var b: PackedVector3Array = info.b
	var inward: PackedVector3Array = info.inward
	var normal: PackedVector3Array = info.normal
	var other: PackedVector3Array = info.other_normal
	var kind: PackedInt32Array = info.kind
	var across: PackedStringArray = info.other_texture
	var count := 0
	# The floors' sides of the inside corners where a floor meets a wall, by the wall's texture.
	for i in a.size():
		if kind[i] >= 0 or normal[i].y < 0.7 or absf(other[i].y) > 0.35:
			continue
		var wall := across[i]
		if not wall in SHEDS or not textures.has(wall):
			continue
		# A floor the island's ground has covered (the fort's) has nothing to show.
		if ground and ground.height_at(Vector2(a[i].x, a[i].z)) > a[i].y + 0.05:
			continue
		count += _lay_along(by_texture, wall, a[i], b[i], inward[i], normal[i], rng, cluster,
			func(p: Vector3) -> float: return p.y)
	var on_floors := count
	if ground:
		count += _lay_in_ground(by_texture, map_root, ground, textures, rng, cluster, water_level)
	_light(by_texture, map_root)
	var node := Node3D.new()
	node.name = "Rubble"
	parent.add_child(node)
	for key: String in by_texture:
		var texture_name := key.get_slice("|", 0)
		var mat: Material = _baked_material(textures[texture_name]) if key.ends_with("|baked") \
				else _material(texture_name, textures[texture_name])
		var per_shape: Array = by_texture[key]
		for k in SHAPES:
			var xforms: Array = per_shape[k][0]
			if xforms.is_empty():
				continue
			var mm := MultiMesh.new()
			mm.transform_format = MultiMesh.TRANSFORM_3D
			mm.use_colors = true
			mm.mesh = _shapes[k]
			mm.instance_count = xforms.size()
			for j in xforms.size():
				mm.set_instance_transform(j, xforms[j])
				mm.set_instance_color(j, per_shape[k][1][j])
			var mmi := MultiMeshInstance3D.new()
			mmi.multimesh = mm
			mmi.material_override = mat
			mmi.visibility_range_end = 70.0
			mmi.visibility_range_end_margin = 8.0
			mmi.visibility_range_fade_mode = GeometryInstance3D.VISIBILITY_RANGE_FADE_SELF
			node.add_child(mmi)
	print("Rubble: %d stones (%d on floors, %d in the ground) in %d ms" % [count, on_floors,
		count - on_floors, Time.get_ticks_msec() - t])
	return node


## Stones along a wall's foot from p to q, on the floor, which runs `into` from the wall.
static func _lay_along(by_texture: Dictionary, wall: String, p: Vector3, q: Vector3, into: Vector3,
		up: Vector3, rng: RandomNumberGenerator, cluster: FastNoiseLite, floor_at: Callable) -> int:
	var length := p.distance_to(q)
	var tries := int(length * DENSITY * 2.0)
	var laid := 0
	for j in tries:
		var f := rng.randf()
		var at: Vector3 = p.lerp(q, f)
		var c := cluster.get_noise_3dv(at) * 0.5 + 0.5
		if rng.randf() > smoothstep(0.3, 0.65, c):
			continue
		# Bigger pieces right at the foot, smaller ones scattered further out.
		var out := rng.randf()
		var s := rng.randf_range(0.05, 0.14) * (1.0 + 1.6 * (1.0 - out) * c)
		var spot := at + into * (s * 0.5 + out * out * 0.55)
		spot.y = floor_at.call(spot)
		if is_nan(spot.y):
			continue
		_add(by_texture, wall, spot, up, s, rng)
		laid += 1
	# A few heaps where a block or two has come down: big pieces against the wall, smaller ones
	# spilling out, piled up toward the middle.
	var piles := int(length * PILES + rng.randf())
	for j in piles:
		var f := rng.randf_range(0.1, 0.9)
		var at: Vector3 = p.lerp(q, f)
		if cluster.get_noise_3dv(at) < -0.2:
			continue
		var reach := rng.randf_range(0.4, 0.9)
		var along := (q - p).normalized()
		for k in int(reach * 30.0):
			var r := sqrt(rng.randf()) * reach
			var ang := rng.randf() * PI
			var off := along * cos(ang) * r * 1.3 + into * sin(ang) * r
			var heap := 1.0 - r / reach
			var s := rng.randf_range(0.07, 0.18) * (0.6 + 0.8 * heap)
			var spot := at + into * s * 0.5 + off
			var ground_y: float = floor_at.call(spot)
			if is_nan(ground_y):
				continue
			spot.y = ground_y + heap * reach * 0.35 * rng.randf_range(0.5, 1.0)
			_add(by_texture, wall, spot, up, s, rng)
			laid += 1
	return laid


## Stones where the map's walls stand in the terrain: along each wall face's line through the
## ground, on the ground, on the open side.
static func _lay_in_ground(by_texture: Dictionary, map_root: Node, ground: TerrainField,
		textures: Dictionary, rng: RandomNumberGenerator, cluster: FastNoiseLite, water_level: float) -> int:
	var laid := 0
	var floor_at := func(p: Vector3) -> float:
		var h := ground.height_at(Vector2(p.x, p.z))
		return NAN if is_nan(h) or h < water_level + 0.1 else h
	for mi: MeshInstance3D in map_root.find_children("*", "MeshInstance3D", true, false):
		if mi.mesh == null or mi.has_meta("is_sky_surface") or mi.has_meta("is_water_surface"):
			continue
		var xform := mi.global_transform
		for s in mi.mesh.get_surface_count():
			var name := (mi.mesh as ArrayMesh).surface_get_name(s) if mi.mesh is ArrayMesh else ""
			if not name in SHEDS or not textures.has(name):
				continue
			var verts: PackedVector3Array = mi.mesh.surface_get_arrays(s)[Mesh.ARRAY_VERTEX]
			for i in range(0, verts.size() - 2, 3):
				var p0 := xform * verts[i]
				var p1 := xform * verts[i + 1]
				var p2 := xform * verts[i + 2]
				var n := (p1 - p0).cross(p2 - p0).normalized()
				if absf(n.y) > 0.35:
					continue
				# Where the triangle's edges cross the ground: the wall's foot through it.
				var crossings: Array[Vector3] = []
				for e in [[p0, p1], [p1, p2], [p2, p0]]:
					var u: Vector3 = e[0]
					var v: Vector3 = e[1]
					var hu: float = floor_at.call(u)
					var hv: float = floor_at.call(v)
					if is_nan(hu) or is_nan(hv):
						continue
					var du := u.y - hu
					var dv := v.y - hv
					if du * dv < 0.0:
						crossings.append(u.lerp(v, du / (du - dv)))
				if crossings.size() == 2:
					var into := Vector3(n.x, 0.0, n.z).normalized()
					laid += _lay_along(by_texture, name, crossings[0], crossings[1], into, Vector3.UP,
						rng, cluster, floor_at)
	return laid


static func _add(by_texture: Dictionary, texture: String, at: Vector3, up: Vector3, s: float,
		rng: RandomNumberGenerator) -> void:
	if not by_texture.has(texture):
		var per_shape := []
		for k in SHAPES:
			per_shape.append([[], []])
		by_texture[texture] = per_shape
	var k := rng.randi() % SHAPES
	var tilt := Basis(Vector3(rng.randf_range(-1, 1), 0, rng.randf_range(-1, 1)).normalized(), rng.randf_range(0.0, 0.5))
	var basis := Basis(Quaternion(Vector3.UP, up)) * tilt * Basis(Vector3.UP, rng.randf() * TAU)
	basis = basis.scaled(Vector3(s * rng.randf_range(0.8, 1.3), s * rng.randf_range(0.5, 0.9), s))
	by_texture[texture][k][0].append(Transform3D(basis, at - up * s * 0.2))
	var tone := rng.randf_range(0.72, 1.0)
	by_texture[texture][k][1].append(Color(tone, tone, tone * 0.97))


## Indoors, where the sky does not reach, each stone takes the map's baked light where it lies
## (GoldSrcEdges.light) and moves to its texture's baked set; outdoors the live sun lights it.
static func _light(by_texture: Dictionary, map_root: Node) -> void:
	var points := PackedVector3Array()
	var normals := PackedVector3Array()
	for texture: String in by_texture:
		for k in SHAPES:
			for x: Transform3D in by_texture[texture][k][0]:
				points.append(x.origin + Vector3.UP * 0.1)
				normals.append(Vector3.UP)
	if points.is_empty():
		return
	var light := GoldSrcEdges.light(map_root, points, normals)
	var n := 0
	for texture: String in by_texture.keys():
		var lit := []
		var baked := []
		for k in SHAPES:
			lit.append([[], []])
			baked.append([[], []])
			var xforms: Array = by_texture[texture][k][0]
			for j in xforms.size():
				var l := light[n]
				n += 1
				var tone: Color = by_texture[texture][k][1][j]
				if l.a >= 0.0 and l.a < 0.1:
					baked[k][0].append(xforms[j])
					baked[k][1].append(Color(l.r * tone.r * 0.5, l.g * tone.g * 0.5, l.b * tone.b * 0.5))
				else:
					lit[k][0].append(xforms[j])
					lit[k][1].append(tone)
		by_texture[texture] = lit
		by_texture[texture + "|baked"] = baked


## The stone's look indoors: the wall's texture in the map's own baked light (shaders/baked_stone).
static func _baked_material(albedo: Texture2D, shape_shading := 0.45) -> ShaderMaterial:
	var mat := ShaderMaterial.new()
	mat.shader = preload("res://shaders/baked_stone.gdshader")
	mat.set_shader_parameter("albedo_texture", albedo)
	mat.set_shader_parameter("texel_metres", Vector2(albedo.get_width(), albedo.get_height()) * 0.025)
	mat.set_shader_parameter("shape_shading", shape_shading)
	return mat


## Each map texture's albedo, by name, from its material.
static func _map_textures(map_root: Node) -> Dictionary:
	var out := {}
	for mi: MeshInstance3D in map_root.find_children("*", "MeshInstance3D", true, false):
		if mi.mesh == null or not mi.mesh is ArrayMesh:
			continue
		for s in mi.mesh.get_surface_count():
			var name := (mi.mesh as ArrayMesh).surface_get_name(s)
			var mat := mi.get_active_material(s) as ShaderMaterial
			if name.is_empty() or out.has(name) or mat == null:
				continue
			var albedo := mat.get_shader_parameter("albedo_texture") as Texture2D
			if albedo:
				out[name] = albedo
	return out


## The stone's look: the wall's texture laid on in world space at the map's own texel size (an inch
## a texel), with its relief and occlusion where it has them.
static func _material(texture_name: String, albedo: Texture2D) -> StandardMaterial3D:
	var mat := StandardMaterial3D.new()
	mat.albedo_texture = albedo
	mat.vertex_color_use_as_albedo = true
	mat.uv1_triplanar = true
	mat.uv1_world_triplanar = true
	var metres := Vector2(albedo.get_width(), albedo.get_height()) * 0.025
	mat.uv1_scale = Vector3(1.0 / metres.x, 1.0 / metres.y, 1.0 / metres.x)
	mat.roughness = 0.95
	# The maps draw their texture times a lightmap that GoldSrc lets brighten it twice over, warm
	# from the compiled sun; under Godot's light a plain material of the same texture looks darker
	# and colder than its wall, so it is brightened and warmed toward it.
	mat.albedo_color = Color(1.4, 1.3, 1.1)
	# Dry, dusty stone: no shine, which at a low angle would otherwise mirror the sky in blue.
	mat.specular_mode = BaseMaterial3D.SPECULAR_DISABLED
	var maps := Surfaces.maps_for(texture_name)
	if not maps.is_empty():
		mat.normal_enabled = true
		mat.normal_texture = maps[0]
		mat.normal_scale = 0.8
		mat.ao_enabled = true
		mat.ao_texture = maps[1]
		mat.ao_texture_channel = BaseMaterial3D.TEXTURE_CHANNEL_RED
	return mat


## A broken bit of stone: a coarse sphere pushed hard in and out and cut flat on a few sides, with
## flat faces, so it reads as a chip off a block and not a pebble.
static func _shape(variant: int) -> Mesh:
	var noise := FastNoiseLite.new()
	noise.seed = variant * 53 + 11
	noise.frequency = 1.1
	var sphere := SphereMesh.new()
	sphere.radial_segments = 7
	sphere.rings = 4
	var arrays := sphere.get_mesh_arrays()
	var verts: PackedVector3Array = arrays[Mesh.ARRAY_VERTEX]
	var indices: PackedInt32Array = arrays[Mesh.ARRAY_INDEX]
	var rng := RandomNumberGenerator.new()
	rng.seed = variant * 7 + 1
	var cuts: Array[Vector4] = []  # plane normal, distance
	for c in 3:
		var n := Vector3(rng.randf_range(-1, 1), rng.randf_range(-0.3, 1), rng.randf_range(-1, 1)).normalized()
		cuts.append(Vector4(n.x, n.y, n.z, rng.randf_range(0.25, 0.4)))
	cuts.append(Vector4(0, -1, 0, 0.2))  # a flat underside to lie on
	var st := SurfaceTool.new()
	st.begin(Mesh.PRIMITIVE_TRIANGLES)
	st.set_smooth_group(-1)
	for i in indices:
		var v := verts[i].normalized()
		var p := v * 0.5 * (1.0 + 0.45 * noise.get_noise_3dv(v * 1.3))
		for cut in cuts:
			var n := Vector3(cut.x, cut.y, cut.z)
			var over := p.dot(n) - cut.w
			if over > 0.0:
				p -= n * over
		st.add_vertex(p)
	st.generate_normals()
	return st.commit()
