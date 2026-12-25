extends Node3D
## A level: the map, imported from its .bsp by goldsrc-godot, with what its entities stand for
## spawned in their place and the player put at info_player_start.

const ShaderWarmup := preload("res://scripts/shader_warmup.gd")

## Entity classname -> the scene spawned in its place. A spawn's root script may take the entity's
## keys in setup(ent), before it enters the tree.
const SPAWNS := {
	"wanderyn_item_lifeboat": preload("res://scenes/entities/lifeboat.tscn"),
	"wanderyn_item_torch": preload("res://scenes/entities/torch.tscn"),
	"wanderyn_item_talltorch": preload("res://scenes/entities/talltorch.tscn"),
	"wanderyn_item_candle": preload("res://scenes/entities/candle.tscn"),
	"wanderyn_item_book": preload("res://scenes/entities/book.tscn"),
	"wanderyn_item_portal": preload("res://scenes/entities/portal.tscn"),
	"wanderyn_weapon_sword": preload("res://scenes/entities/sword.tscn"),
	"wanderyn_weapon_oar": preload("res://scenes/entities/oar.tscn"),
	"wanderyn_weapon_crossbow": preload("res://scenes/entities/crossbow.tscn"),
	"wanderyn_monster_soldier": preload("res://scenes/entities/soldier.tscn"),
	"wanderyn_monster_darkling": preload("res://scenes/entities/darkling.tscn"),
	"wanderyn_monster_golem": preload("res://scenes/entities/golem.tscn"),
	"wanderyn_story": preload("res://scenes/entities/story_point.tscn"),
}
## wanderyn_effect is a fire, or by type 3 the portal's swirl. Type 0, the wall torch's fire, comes
## with the torch.
const FLAME := preload("res://scenes/entities/flame.tscn")
const PORTAL_SPRITE := preload("res://scenes/entities/portal_sprite.tscn")
## Spawns named after their entity's targetname, which StoryManager looks them up by.
const NAMED := ["wanderyn_monster_golem", "wanderyn_item_portal", "wanderyn_effect"]

## The importer turns each entity node so its -Z faces the entity's way; this game's models,
## converted from the original's, face +X unturned, a quarter turn on.
const MODEL_FACING := PI / 2

@export var bsp_name: String = ""
@export var player_scene: PackedScene

var soldiers: Dictionary = {}  # name -> Soldier
var story_points: Dictionary = {}  # "Name_N" -> StoryPoint


func _enter_tree() -> void:
	# Before the children's _ready: the sky converts the models' materials for its clouds there,
	# and takes the surface detail up only if it is already on them.
	Surfaces.watch(self)


func _ready() -> void:
	if not bsp_name.is_empty():
		# The goldsrc plugin imports each .bsp to a scene (options in its .bsp.import).
		var map := load("res://assets/maps/%s.bsp" % bsp_name) as PackedScene
		if map:
			var map_root := map.instantiate()
			add_child(map_root)
			_hide_sky_brushes(map_root)
			_set_color_space(map_root)
			var ground := _ground_field() if Surfaces.enabled() else null
			if Surfaces.apply_map(map_root, ground) > 0:
				var cover := get_node_or_null("GroundCover")
				Rubble.scatter(self, map_root, ground, cover.water_level if cover else -INF)
				Trim.build(self, map_root)
			# A map that knows its sun's share, for a sky that lights the maps itself (sky.gd).
			if map_root.has_meta("sun"):
				get_tree().call_group("sky", "use_map_sun")
		else:
			push_warning("LevelLoader: map not imported: %s" % bsp_name)
	# The importer leaves a node per entity, its keys in the "entity" meta.
	var entity_nodes: Array[Node] = find_children("*", "Node3D", true, false).filter(
		func(n: Node) -> bool: return n.has_meta("entity"))
	var start: Node3D = null
	for node in entity_nodes:
		var classname: String = node.get_meta("entity").get("classname", "")
		if classname == "info_player_start" and start == null:
			start = node
		if classname.begins_with("wanderyn_") or classname == "light":
			node.visible = false
	_spawn_player(start)
	for node in entity_nodes:
		_spawn(node, node.get_meta("entity"))
	_register_with_story_manager()
	ShaderWarmup.run(self, get_node_or_null("Weather"))


## The level's terrain as heights, or null where it has none (the cathedral).
func _ground_field() -> TerrainField:
	var terrain := get_node_or_null("Terrain") as Node3D
	return TerrainField.of(terrain) if terrain else null


## The map's sky brushes draw goldsrc's cubemap sky, and this game has no cubemap for it: hidden,
## the environment's sky shows through them, as it would through the brushes.
func _hide_sky_brushes(map_root: Node) -> void:
	for mi in map_root.find_children("*", "MeshInstance3D", true, false):
		if mi.has_meta("is_sky_surface"):
			mi.visible = false


## The map's shaders composite in gamma, as GoldSrc did, and must be told whether the renderer
## wants their output linear (Forward+, Mobile) or as it is (Compatibility).
func _set_color_space(map_root: Node) -> void:
	var linear := RenderingServer.get_current_rendering_method() != "gl_compatibility"
	for mi in map_root.find_children("*", "MeshInstance3D", true, false):
		for i in mi.get_surface_override_material_count():
			var mat := mi.get_active_material(i) as ShaderMaterial
			if mat:
				mat.set_shader_parameter("linear_output", linear)


func _spawn_player(start: Node3D) -> void:
	var player := get_node_or_null("Player") as CharacterBody3D
	if player == null:
		player = get_tree().get_first_node_in_group("player") as CharacterBody3D
	if player == null and player_scene:
		player = player_scene.instantiate()
		add_child(player)
	if player == null:
		return
	var at := Vector3.ZERO
	player.rotation.y = 0.0
	if start:
		at = start.global_position
		# The camera looks down the player's -Z, which the start node points along its facing.
		player.rotation.y = start.rotation.y
	player.velocity = Vector3.ZERO
	_position_player_on_floor.call_deferred(player, at)


## What the entity at `at` stands for, spawned there.
func _spawn(at: Node3D, ent: Dictionary) -> void:
	if not ent.has("origin"):
		return
	var classname: String = ent.get("classname", "")
	if classname in ["light", "light_spot"]:
		_spawn_light(at, ent)
		return
	var scene: PackedScene = _effect(ent) if classname == "wanderyn_effect" else SPAWNS.get(classname)
	if scene == null:
		return
	var node: Node3D = scene.instantiate()
	node.position = at.global_position
	node.rotation.y = at.rotation.y + MODEL_FACING
	# What physics moves starts half a metre up and drops into place.
	if node is RigidBody3D and not node.freeze:
		node.position.y += 0.5
	if classname in NAMED and not ent.get("targetname", "").is_empty():
		node.name = ent["targetname"]
	if node.has_method("setup"):
		node.setup(ent)
	add_child(node)
	if node is Soldier and not node.soldier_name.is_empty():
		soldiers[node.soldier_name] = node
	elif node is StoryPoint:
		story_points[node.key] = node
	elif node is Golem and StoryManager:
		StoryManager.register_golem(node)
	elif node is PortalSprite and StoryManager:
		StoryManager.register_portal_sprite(node)


func _effect(ent: Dictionary) -> PackedScene:
	match int(ent.get("type", "0")):
		0:
			return null
		3:
			return PORTAL_SPRITE
	return FLAME


func _register_with_story_manager() -> void:
	if not StoryManager:
		return

	# If this is the cathedral level and story hasn't progressed to LEVEL_2 yet,
	# set it now (allows testing cathedral directly)
	if "cathedral" in name.to_lower():
		if StoryManager.current_state < StoryManager.State.LEVEL_2:
			StoryManager.current_state = StoryManager.State.LEVEL_2

	for soldier_name in soldiers:
		StoryManager.register_soldier(soldier_name, soldiers[soldier_name])
	for point_key in story_points:
		StoryManager.register_story_point(point_key, story_points[point_key])


func _position_player_on_floor(player: Node3D, pos: Vector3) -> void:
	# Disable physics while we wait
	player.set_physics_process(false)

	# Let the world's bodies settle into the physics space first.
	await get_tree().physics_frame

	var floor_pos = _trace_to_floor(pos)
	player.global_position = floor_pos + Vector3(0, 0.1, 0)
	player.velocity = Vector3.ZERO

	# Re-enable physics
	player.set_physics_process(true)


func _trace_to_floor(pos: Vector3) -> Vector3:
	var space_state = get_world_3d().direct_space_state
	var start = pos + Vector3(0, 2, 0)
	var end = pos - Vector3(0, 10, 0)

	# Trace against layer 1 (static world geometry)
	var query = PhysicsRayQueryParameters3D.create(start, end, 1)
	var result = space_state.intersect_ray(query)

	if result:
		return result.position

	return pos


func _spawn_light(at: Node3D, ent: Dictionary) -> void:
	var pos = at.global_position

	# Parse light color and intensity
	var light_str = ent.get("_light", "255 255 255 200")
	var parts = light_str.split(" ")
	var color = Color.WHITE
	var energy = 1.0

	if parts.size() >= 3:
		color = Color(float(parts[0]) / 255.0, float(parts[1]) / 255.0, float(parts[2]) / 255.0)
	if parts.size() >= 4:
		energy = float(parts[3]) / 200.0  # Normalize intensity

	var light = OmniLight3D.new()
	light.position = pos
	light.light_color = color
	light.light_energy = energy
	# Metres. It casts no shadow, so a small one (tools/bake_light.py) keeps to its room by this.
	light.omni_range = float(ent.get("range", "20"))
	light.shadow_enabled = false  # Too many shadows is expensive
	light.light_cull_mask &= ~2  # the map (layer 2) has this light baked in
	# Nothing burns where a map's light stands, often in a wall or the floor: in the desktop's haze
	# (scripts/interior.gd) it would show as a glowing ball.
	light.light_volumetric_fog_energy = 0.0

	add_child(light)
