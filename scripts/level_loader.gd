extends Node3D
## Level Loader
##
## Loads BSP entity data and sets up the level (spawn points, lights, etc.)

@export var entity_json_path: String = ""
@export var player_scene: PackedScene

var entities: Array = []
var spawn_point: Vector3 = Vector3.ZERO
var spawn_angle: float = 0.0
var soldiers: Dictionary = {}  # name -> Soldier
var story_points: Dictionary = {}  # "Name_N" -> StoryPoint


func _ready() -> void:
	_load_entities()
	_spawn_player()
	_setup_entities()
	_configure_fog()


func _load_entities() -> void:
	if entity_json_path.is_empty():
		push_warning("No entity JSON path specified")
		return

	if not FileAccess.file_exists(entity_json_path):
		push_warning("Entity file not found: " + entity_json_path)
		return

	var file = FileAccess.open(entity_json_path, FileAccess.READ)
	var json_text = file.get_as_text()
	file.close()

	var json = JSON.new()
	var error = json.parse(json_text)
	if error != OK:
		push_error("Failed to parse entity JSON: " + json.get_error_message())
		return

	entities = json.data

	# Find spawn point
	for ent in entities:
		var classname = ent.get("classname", "")
		if classname == "info_player_start":
			if ent.has("origin_vec"):
				var origin = ent["origin_vec"]
				spawn_point = Vector3(origin[0], origin[1], origin[2])
			if ent.has("angles"):
				var angles = ent["angles"].split(" ")
				if angles.size() >= 2:
					# Subtract 180 to flip direction for coordinate system conversion
					spawn_angle = deg_to_rad(float(angles[1]) - 180)
			break


func _spawn_player() -> void:
	# Find existing player (check children first, then scene tree)
	var player: CharacterBody3D = null

	# Look for Player node as direct child
	player = get_node_or_null("Player") as CharacterBody3D
	if player == null:
		# Try finding by group
		player = get_tree().get_first_node_in_group("player") as CharacterBody3D

	if player == null and player_scene:
		player = player_scene.instantiate()
		add_child(player)

	if player:
		player.rotation.y = spawn_angle
		player.velocity = Vector3.ZERO
		# Defer floor trace until physics is ready
		_position_player_on_floor.call_deferred(player, spawn_point)


func _setup_entities() -> void:
	# Process other entities (lights, triggers, items, etc.)
	for ent in entities:
		var classname = ent.get("classname", "")

		match classname:
			"light", "light_spot":
				_create_light(ent)
			"light_environment":
				_setup_environment_light(ent)
			"wanderyn_item_lifeboat":
				_spawn_physics_item(ent, "res://assets/models/Lifeboat/lifeboat.glb", Vector3(1.5, 0.5, 3.0))
			"wanderyn_item_torch":
				_spawn_torch(ent)
			"wanderyn_item_talltorch":
				_spawn_talltorch(ent)
			"wanderyn_weapon_sword":
				_spawn_weapon(ent, "res://assets/models/Sword/sword.glb", "Sword")
			"wanderyn_weapon_oar":
				_spawn_weapon(ent, "res://assets/models/Oar/oar.glb", "Oar")
			"wanderyn_item_candle":
				_spawn_candle(ent)
			"wanderyn_item_book":
				_spawn_item(ent, "res://assets/models/Book/book.glb")
			"wanderyn_monster_soldier":
				_spawn_soldier(ent)
			"wanderyn_monster_darkling":
				_spawn_darkling(ent)
			"wanderyn_monster_golem":
				_spawn_golem(ent)
			"wanderyn_weapon_crossbow":
				_spawn_crossbow(ent)
			"wanderyn_item_portal":
				_spawn_portal(ent)
			"wanderyn_effect":
				_spawn_effect(ent)
			"wanderyn_story":
				_spawn_story_point(ent)

	# Register soldiers and story points with StoryManager after all are spawned
	_register_with_story_manager()


func _register_with_story_manager() -> void:
	if not StoryManager:
		return

	# If this is the cathedral level and story hasn't progressed to LEVEL_2 yet,
	# set it now (allows testing cathedral directly)
	if "cathedral" in entity_json_path.to_lower():
		if StoryManager.current_state < StoryManager.State.LEVEL_2:
			StoryManager.current_state = StoryManager.State.LEVEL_2

	for soldier_name in soldiers:
		StoryManager.register_soldier(soldier_name, soldiers[soldier_name])
	for point_key in story_points:
		StoryManager.register_story_point(point_key, story_points[point_key])


func _position_player_on_floor(player: Node3D, pos: Vector3) -> void:
	# Disable physics while we wait
	player.set_physics_process(false)

	# Wait for collision to be generated (mesh_collider waits 1 process frame)
	await get_tree().process_frame
	await get_tree().process_frame
	await get_tree().physics_frame

	var floor_pos = _trace_to_floor(pos)
	player.global_position = floor_pos + Vector3(0, 0.1, 0)
	player.velocity = Vector3.ZERO

	# Re-enable physics
	player.set_physics_process(true)


func _trace_to_floor(pos: Vector3) -> Vector3:
	var space_state = get_world_3d().direct_space_state
	var start = pos + Vector3(0, 50, 0)
	var end = pos - Vector3(0, 100, 0)

	# Trace against layer 1 (static world geometry)
	var query = PhysicsRayQueryParameters3D.create(start, end, 1)
	var result = space_state.intersect_ray(query)

	if result:
		return result.position

	return pos


func _create_light(ent: Dictionary) -> void:
	if not ent.has("origin_vec"):
		return

	var origin = ent["origin_vec"]
	var pos = Vector3(origin[0], origin[1], origin[2])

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
	light.omni_range = 20.0  # Default range
	light.shadow_enabled = false  # Too many shadows is expensive

	add_child(light)


func _setup_environment_light(_ent: Dictionary) -> void:
	# Environment light is handled by the Sky script
	pass


func _configure_fog() -> void:
	# Fog disabled - user found it looked odd
	var is_outdoor = false

	# Find Sky controller and set fog mode
	var sky = get_tree().get_first_node_in_group("sky")
	if sky == null:
		# Try to find by class name
		for node in get_tree().get_nodes_in_group(""):
			if node.get_script() and "sky" in node.get_script().resource_path.to_lower():
				sky = node
				break

	if sky == null:
		# Try finding in scene tree
		sky = get_tree().root.find_child("Sky", true, false)

	if sky and sky.has_method("set") and "is_outdoor" in sky:
		sky.is_outdoor = is_outdoor


func _spawn_item(ent: Dictionary, model_path: String, item_scale: float = 0.025) -> void:
	if not ent.has("origin_vec"):
		return

	var scene = load(model_path) as PackedScene
	if scene == null:
		push_warning("Could not load item model: " + model_path)
		return

	var item = scene.instantiate()

	var origin = ent["origin_vec"]
	item.position = Vector3(origin[0], origin[1], origin[2])

	# Apply scale to match BSP world scale
	item.scale = Vector3(item_scale, item_scale, item_scale)

	# Apply rotation: -90 on X to convert from Z-up to Y-up, then yaw from angles
	item.rotation.x = deg_to_rad(-90)
	if ent.has("angles"):
		var angles = ent["angles"].split(" ")
		if angles.size() >= 2:
			item.rotation.y = deg_to_rad(float(angles[1]))

	add_child(item)


func _spawn_physics_item(ent: Dictionary, model_path: String, collision_size: Vector3, item_scale: float = 0.025) -> void:
	if not ent.has("origin_vec"):
		return

	var model_scene = load(model_path) as PackedScene
	if model_scene == null:
		push_warning("Could not load physics item model: " + model_path)
		return

	# Create RigidBody3D for physics
	var body = RigidBody3D.new()
	body.collision_layer = 4  # Item layer
	body.collision_mask = 1   # Collide with world
	body.gravity_scale = 1.0
	body.linear_damp = 3.0
	body.angular_damp = 3.0

	var origin = ent["origin_vec"]
	# Spawn slightly above to let physics drop it
	body.position = Vector3(origin[0], origin[1] + 0.5, origin[2])

	# Apply rotation from entity angles
	if ent.has("angles"):
		var angles = ent["angles"].split(" ")
		if angles.size() >= 2:
			body.rotation.y = deg_to_rad(float(angles[1]))

	# Add physics collision shape
	var collision = CollisionShape3D.new()
	var shape = BoxShape3D.new()
	shape.size = collision_size
	collision.shape = shape
	body.add_child(collision)

	# Instantiate the model as a child
	var model = model_scene.instantiate()
	model.scale = Vector3(item_scale, item_scale, item_scale)
	model.rotation.x = deg_to_rad(-90)
	body.add_child(model)

	add_child(body)


func _spawn_weapon(ent: Dictionary, model_path: String, weapon_name: String) -> void:
	if not ent.has("origin_vec"):
		return

	var model_scene = load(model_path) as PackedScene
	if model_scene == null:
		push_warning("Could not load weapon model: " + model_path)
		return

	# Create Weapon node (RigidBody3D)
	var weapon = Weapon.new()
	weapon.name = weapon_name
	weapon.pickup_radius = 1.2  # Easy to pick up
	if weapon_name == "Sword":
		weapon.damage = 2.0

	var origin = ent["origin_vec"]
	# Spawn slightly above to let physics drop it
	weapon.position = Vector3(origin[0], origin[1] + 0.5, origin[2])

	# Apply rotation from entity angles
	if ent.has("angles"):
		var angles = ent["angles"].split(" ")
		if angles.size() >= 2:
			weapon.rotation.y = deg_to_rad(float(angles[1]))

	# Add physics collision shape (for hitting ground)
	var collision = CollisionShape3D.new()
	var shape = BoxShape3D.new()
	shape.size = Vector3(0.3, 0.1, 0.8)  # Flat box for weapon
	collision.shape = shape
	weapon.add_child(collision)

	# Instantiate the model as a child
	var model = model_scene.instantiate()
	model.scale = Vector3(0.025, 0.025, 0.025)
	model.rotation.x = deg_to_rad(-90)
	weapon.add_child(model)

	add_child(weapon)


func _spawn_crossbow(ent: Dictionary) -> void:
	if not ent.has("origin_vec"):
		return

	var model_path = "res://assets/models/Crossbow/crossbow.glb"
	var model_scene = load(model_path) as PackedScene
	if model_scene == null:
		push_warning("Could not load crossbow model: " + model_path)
		return

	# Create Crossbow node (uses Crossbow class which extends Weapon)
	var crossbow = Crossbow.new()
	crossbow.name = "Crossbow"
	crossbow.pickup_radius = 1.2

	var origin = ent["origin_vec"]
	crossbow.position = Vector3(origin[0], origin[1] + 0.5, origin[2])

	if ent.has("angles"):
		var angles = ent["angles"].split(" ")
		if angles.size() >= 2:
			crossbow.rotation.y = deg_to_rad(float(angles[1]))

	# Add physics collision shape
	var collision = CollisionShape3D.new()
	var shape = BoxShape3D.new()
	shape.size = Vector3(0.3, 0.1, 0.8)
	collision.shape = shape
	crossbow.add_child(collision)

	# Instantiate the model as a child
	var model = model_scene.instantiate()
	model.scale = Vector3(0.025, 0.025, 0.025)
	model.rotation.x = deg_to_rad(-90)
	crossbow.add_child(model)

	add_child(crossbow)


func _spawn_creature(ent: Dictionary, model_path: String, creature_class: GDScript, creature_scale: float = 0.025) -> void:
	if not ent.has("origin_vec"):
		return

	var model_scene = load(model_path) as PackedScene
	if model_scene == null:
		push_warning("Could not load creature model: " + model_path)
		return

	# Create creature instance with proper class
	var creature = creature_class.new()

	var origin = ent["origin_vec"]
	creature.position = Vector3(origin[0], origin[1], origin[2])

	# Apply rotation from entity angles
	if ent.has("angles"):
		var angles = ent["angles"].split(" ")
		if angles.size() >= 2:
			creature.rotation.y = deg_to_rad(float(angles[1]))

	# Store entity name if present (for story system)
	if ent.has("targetname") and creature.has_method("set"):
		creature.set("entity_name", ent.get("targetname", ""))

	# Instantiate the model as a child BEFORE adding to tree so _ready finds it
	var model = model_scene.instantiate()
	model.scale = Vector3(creature_scale, creature_scale, creature_scale)
	model.rotation.x = deg_to_rad(-90)
	creature.add_child(model)

	add_child(creature)



func _spawn_soldier(ent: Dictionary) -> void:
	if not ent.has("origin_vec"):
		return

	var model_path = "res://assets/models/Soldier/soldier.glb"
	var model_scene = load(model_path) as PackedScene
	if model_scene == null:
		push_warning("Could not load soldier model: " + model_path)
		return

	var soldier = Soldier.new()

	var origin = ent["origin_vec"]
	soldier.position = Vector3(origin[0], origin[1], origin[2])

	# Apply rotation from entity angles
	if ent.has("angles"):
		var angles = ent["angles"].split(" ")
		if angles.size() >= 2:
			soldier.rotation.y = deg_to_rad(float(angles[1]))

	# Set soldier name from targetname
	var soldier_name = ent.get("targetname", "")
	soldier.soldier_name = soldier_name

	# Set skin from "body" property (C++ default: 0. Bob=0, Fred=1, Jeff=2)
	soldier.skin_index = int(ent.get("body", "0"))

	# Instantiate the model as a child
	var model = model_scene.instantiate()
	model.scale = Vector3(0.025, 0.025, 0.025)
	model.rotation.x = deg_to_rad(-90)
	soldier.add_child(model)

	add_child(soldier)

	# Store in dictionary for story manager
	if not soldier_name.is_empty():
		soldiers[soldier_name] = soldier



func _spawn_darkling(ent: Dictionary) -> void:
	if not ent.has("origin_vec"):
		return

	var model_path = "res://assets/models/Darkling/darkling.glb"
	var model_scene = load(model_path) as PackedScene
	if model_scene == null:
		push_warning("Could not load darkling model: " + model_path)
		return

	var darkling = Darkling.new()

	var origin = ent["origin_vec"]
	darkling.position = Vector3(origin[0], origin[1], origin[2])

	# Apply rotation from entity angles
	if ent.has("angles"):
		var angles = ent["angles"].split(" ")
		if angles.size() >= 2:
			darkling.rotation.y = deg_to_rad(float(angles[1]))

	# Set skin from "body" property
	var body = int(ent.get("body", "-1"))
	darkling.skin_index = body

	# Only body=1 darklings spawn as meteors (C++ Darkling.cpp:219-222)
	darkling.spawn_as_meteor = (body == 1)

	# Set initial target name (for triggering the meteor roll)
	darkling.initial_target_name = ent.get("target", "Player")

	# Instantiate the model as a child
	var model = model_scene.instantiate()
	model.scale = Vector3(0.025, 0.025, 0.025)
	model.rotation.x = deg_to_rad(-90)
	darkling.add_child(model)

	add_child(darkling)



func _spawn_story_point(ent: Dictionary) -> void:
	if not ent.has("origin_vec"):
		return

	var point = StoryPoint.new()

	var origin = ent["origin_vec"]
	point.position = Vector3(origin[0], origin[1], origin[2])

	# Set story point properties
	point.character_name = ent.get("targetname", "")
	point.point_number = int(ent.get("number", "0"))

	add_child(point)

	# Store in dictionary with key "Name_N"
	var key = "%s_%d" % [point.character_name, point.point_number]
	story_points[key] = point



func _spawn_candle(ent: Dictionary) -> void:
	if not ent.has("origin_vec"):
		return

	var model_path = "res://assets/models/Candle/candle.glb"
	var model_scene = load(model_path) as PackedScene
	if model_scene == null:
		push_warning("Could not load candle model: " + model_path)
		return

	var candle = Candle.new()

	var origin = ent["origin_vec"]
	candle.position = Vector3(origin[0], origin[1], origin[2])

	# Apply rotation from entity angles
	if ent.has("angles"):
		var angles = ent["angles"].split(" ")
		if angles.size() >= 2:
			candle.rotation.y = deg_to_rad(float(angles[1]))

	# Instantiate the model as a child
	var model = model_scene.instantiate()
	model.scale = Vector3(0.025, 0.025, 0.025)
	model.rotation.x = deg_to_rad(-90)
	candle.add_child(model)

	add_child(candle)



func _spawn_torch(ent: Dictionary) -> void:
	if not ent.has("origin_vec"):
		return

	var model_path = "res://assets/models/Torch/torch.glb"
	var model_scene = load(model_path) as PackedScene
	if model_scene == null:
		push_warning("Could not load torch model: " + model_path)
		return

	var torch = Torch.new()

	var origin = ent["origin_vec"]
	torch.position = Vector3(origin[0], origin[1], origin[2])

	if ent.has("angles"):
		var angles = ent["angles"].split(" ")
		if angles.size() >= 2:
			torch.rotation.y = deg_to_rad(float(angles[1]))

	var model = model_scene.instantiate()
	model.scale = Vector3(0.025, 0.025, 0.025)
	model.rotation.x = deg_to_rad(-90)
	torch.add_child(model)

	# Attach fire effect at torch tip (local coords, rotates with torch)
	# Torch sticks out along local -Z and tips upward
	_attach_flame(torch, Vector3(0, 1.3, 0.65), 12, 1.0, 4.0, 1.2)

	add_child(torch)


func _spawn_talltorch(ent: Dictionary) -> void:
	if not ent.has("origin_vec"):
		return

	var model_path = "res://assets/models/Talltorch/talltorch.glb"
	var model_scene = load(model_path) as PackedScene
	if model_scene == null:
		push_warning("Could not load talltorch model: " + model_path)
		return

	var talltorch = Talltorch.new()

	var origin = ent["origin_vec"]
	talltorch.position = Vector3(origin[0], origin[1], origin[2])

	if ent.has("angles"):
		var angles = ent["angles"].split(" ")
		if angles.size() >= 2:
			talltorch.rotation.y = deg_to_rad(float(angles[1]))

	var model = model_scene.instantiate()
	model.scale = Vector3(0.025, 0.025, 0.025)
	model.rotation.x = deg_to_rad(-90)
	talltorch.add_child(model)

	add_child(talltorch)


func _spawn_golem(ent: Dictionary) -> void:
	if not ent.has("origin_vec"):
		return

	var model_path = "res://assets/models/Golem/golem.glb"
	var model_scene = load(model_path) as PackedScene
	if model_scene == null:
		push_warning("Could not load golem model: " + model_path)
		return

	var golem = Golem.new()

	var origin = ent["origin_vec"]
	golem.position = Vector3(origin[0], origin[1], origin[2])

	# Apply rotation from entity angles
	if ent.has("angles"):
		var angles = ent["angles"].split(" ")
		if angles.size() >= 2:
			golem.rotation.y = deg_to_rad(float(angles[1]))

	# Instantiate the model as a child
	var model = model_scene.instantiate()
	model.scale = Vector3(0.025, 0.025, 0.025)
	model.rotation.x = deg_to_rad(-90)
	golem.add_child(model)

	add_child(golem)

	var golem_name = ent.get("targetname", "Golem")
	golem.name = golem_name

	# Register with StoryManager
	if StoryManager:
		StoryManager.register_golem(golem)



func _spawn_portal(ent: Dictionary) -> void:
	if not ent.has("origin_vec"):
		return

	var model_path = "res://assets/models/Portal/portal.glb"
	var model_scene = load(model_path) as PackedScene
	if model_scene == null:
		push_warning("Could not load portal model: " + model_path)
		return

	# Portal as StaticBody3D with collision
	var portal = StaticBody3D.new()
	portal.name = ent.get("targetname", "Portal")
	portal.collision_layer = 1  # World layer
	portal.collision_mask = 0   # Doesn't need to detect anything

	var origin = ent["origin_vec"]
	portal.position = Vector3(origin[0], origin[1], origin[2])

	# Apply rotation from entity angles
	if ent.has("angles"):
		var angles = ent["angles"].split(" ")
		if angles.size() >= 2:
			portal.rotation.y = deg_to_rad(float(angles[1]))

	# Add collision shape - portal frame is roughly an arch
	var collision = CollisionShape3D.new()
	var box = BoxShape3D.new()
	box.size = Vector3(2.0, 3.0, 0.5)  # Wide, tall, thin arch
	collision.shape = box
	collision.position.y = 1.5  # Center the collision box vertically
	portal.add_child(collision)

	# Instantiate the model as a child
	var model = model_scene.instantiate()
	model.scale = Vector3(0.025, 0.025, 0.025)
	model.rotation.x = deg_to_rad(-90)
	portal.add_child(model)

	add_child(portal)



func _spawn_effect(ent: Dictionary) -> void:
	if not ent.has("origin_vec"):
		return

	var effect_type = int(ent.get("type", "0"))

	# Type 0 (wall torch fire) is now handled by _spawn_torch directly
	if effect_type == 0:
		return

	# Portal sprite effect (type 3)
	if effect_type == 3:
		_spawn_portal_sprite(ent)
		return

	var origin = ent["origin_vec"]
	var pos = Vector3(origin[0], origin[1], origin[2])

	# Create flame effect node
	var effect = Node3D.new()
	effect.position = pos

	# Flame particle settings vary by type
	var particle_count: int
	var particle_scale: float
	var light_range: float
	var light_energy: float

	match effect_type:
		0:  # Regular torch flame (Firefire)
			particle_count = 12
			particle_scale = 1.0
			light_range = 4.0
			light_energy = 1.2
		1:  # Tall torch flame (Terfire2)
			particle_count = 14
			particle_scale = 1.2
			light_range = 5.0
			light_energy = 1.5
		2:  # Large fire (FireHL)
			particle_count = 20
			particle_scale = 2.0
			light_range = 8.0
			light_energy = 2.0
		_:
			particle_count = 12
			particle_scale = 1.0
			light_range = 4.0
			light_energy = 1.2

	# Local offset - original used Vector3(0,0,10) in Z-up = 0.25 units up in Godot
	var flame_offset = Vector3(0, 0.25, 0)

	# Add warm point light
	var light = OmniLight3D.new()
	light.position = flame_offset
	light.light_color = Color(1.0, 0.55, 0.15)
	light.light_energy = light_energy
	light.omni_range = light_range
	light.omni_attenuation = 1.2
	light.shadow_enabled = false
	effect.add_child(light)

	# Add flame particles
	var particles = GPUParticles3D.new()
	particles.position = flame_offset
	particles.amount = particle_count
	particles.lifetime = 0.5
	particles.emitting = true

	var mat = ParticleProcessMaterial.new()
	mat.direction = Vector3(0, 1, 0)
	mat.spread = 15.0
	mat.initial_velocity_min = 0.15 * particle_scale
	mat.initial_velocity_max = 0.35 * particle_scale
	mat.gravity = Vector3(0, 0.5, 0)
	mat.scale_min = 0.8 * particle_scale
	mat.scale_max = 1.3 * particle_scale

	var gradient = Gradient.new()
	gradient.set_color(0, Color(1.0, 0.45, 0.05, 0.6))
	gradient.set_color(1, Color(1.0, 0.8, 0.25, 0.0))
	var gradient_tex = GradientTexture1D.new()
	gradient_tex.gradient = gradient
	mat.color_ramp = gradient_tex

	particles.process_material = mat

	var quad = QuadMesh.new()
	quad.size = Vector2(0.05, 0.09) * particle_scale
	particles.draw_pass_1 = quad

	var particle_mat = StandardMaterial3D.new()
	particle_mat.billboard_mode = BaseMaterial3D.BILLBOARD_ENABLED
	particle_mat.shading_mode = BaseMaterial3D.SHADING_MODE_UNSHADED
	particle_mat.vertex_color_use_as_albedo = true
	particle_mat.transparency = BaseMaterial3D.TRANSPARENCY_ALPHA_DEPTH_PRE_PASS
	particle_mat.albedo_color = Color.WHITE
	particles.material_override = particle_mat

	effect.add_child(particles)

	# Add burning sound for fire effects
	var audio = AudioStreamPlayer3D.new()
	var stream = load("res://assets/sounds/burning1.ogg") as AudioStream
	if stream:
		audio.stream = stream
		audio.volume_db = -18.0
		audio.max_distance = 15.0
		audio.bus = "SFX"
		audio.autoplay = true
		# Note: AudioStreamPlayer3D doesn't have a built-in loop property
		# The stream itself needs to be set to loop in the import settings
		effect.add_child(audio)

	add_child(effect)


func _attach_flame(parent: Node3D, local_pos: Vector3, particle_count: int, particle_scale: float, light_range: float, light_energy: float) -> void:
	var flame = Node3D.new()
	flame.position = local_pos

	# Warm point light
	var light = OmniLight3D.new()
	light.light_color = Color(1.0, 0.55, 0.15)
	light.light_energy = light_energy
	light.omni_range = light_range
	light.omni_attenuation = 1.2
	light.shadow_enabled = false
	flame.add_child(light)

	# Flame particles
	var particles = GPUParticles3D.new()
	particles.amount = particle_count
	particles.lifetime = 0.5
	particles.emitting = true

	var mat = ParticleProcessMaterial.new()
	mat.direction = Vector3(0, 1, 0)
	mat.spread = 15.0
	mat.initial_velocity_min = 0.15 * particle_scale
	mat.initial_velocity_max = 0.35 * particle_scale
	mat.gravity = Vector3(0, 0.5, 0)
	mat.scale_min = 0.8 * particle_scale
	mat.scale_max = 1.3 * particle_scale

	var gradient = Gradient.new()
	gradient.set_color(0, Color(1.0, 0.45, 0.05, 0.6))
	gradient.set_color(1, Color(1.0, 0.8, 0.25, 0.0))
	var gradient_tex = GradientTexture1D.new()
	gradient_tex.gradient = gradient
	mat.color_ramp = gradient_tex

	particles.process_material = mat

	var quad = QuadMesh.new()
	quad.size = Vector2(0.05, 0.09) * particle_scale
	particles.draw_pass_1 = quad

	var particle_mat = StandardMaterial3D.new()
	particle_mat.billboard_mode = BaseMaterial3D.BILLBOARD_ENABLED
	particle_mat.shading_mode = BaseMaterial3D.SHADING_MODE_UNSHADED
	particle_mat.vertex_color_use_as_albedo = true
	particle_mat.transparency = BaseMaterial3D.TRANSPARENCY_ALPHA_DEPTH_PRE_PASS
	particle_mat.albedo_color = Color.WHITE
	particles.material_override = particle_mat

	flame.add_child(particles)

	# Burning sound
	var audio = AudioStreamPlayer3D.new()
	var stream = load("res://assets/sounds/burning1.ogg") as AudioStream
	if stream:
		audio.stream = stream
		audio.volume_db = -18.0
		audio.max_distance = 15.0
		audio.bus = "SFX"
		audio.autoplay = true
		flame.add_child(audio)

	parent.add_child(flame)


func _spawn_portal_sprite(ent: Dictionary) -> void:
	if not ent.has("origin_vec"):
		return

	var origin = ent["origin_vec"]
	var pos = Vector3(origin[0], origin[1], origin[2])

	# Load portal sprite frames into an array
	var textures: Array[Texture2D] = []
	for i in range(1, 8):  # portal101 through portal107
		var path = "res://assets/sprites/Portal/portal10%d_low.bmp" % i
		var tex = load(path) as Texture2D
		if tex:
			textures.append(tex)
		else:
			push_warning("Could not load portal frame: " + path)

	if textures.is_empty():
		push_warning("No portal textures loaded!")
		return


	# Create a Node3D container for the portal effect
	var portal_node = Node3D.new()
	portal_node.name = ent.get("targetname", "PortalSprite")
	portal_node.position = pos + Vector3(0, 1.8, 0)

	# Create MeshInstance3D with QuadMesh for the portal sprite
	var mesh_instance = MeshInstance3D.new()
	mesh_instance.name = "PortalMesh"

	var quad = QuadMesh.new()
	quad.size = Vector2(3.0375, 3.0375)  # Size in world units (3.375 * 0.9)
	mesh_instance.mesh = quad

	# Create shader material with additive blending
	var shader_code = """
shader_type spatial;
render_mode blend_add, unshaded, cull_disabled, depth_draw_opaque;

uniform sampler2D portal_texture : source_color;

void fragment() {
	vec4 col = texture(portal_texture, UV);
	float brightness = max(col.r, max(col.g, col.b));
	ALBEDO = col.rgb * 1.5;
	ALPHA = brightness;
}
"""
	var shader = Shader.new()
	shader.code = shader_code
	var mat = ShaderMaterial.new()
	mat.shader = shader
	mat.set_shader_parameter("portal_texture", textures[0])
	mesh_instance.material_override = mat

	# Store animation data on the node for _process
	mesh_instance.set_meta("portal_textures", textures)
	mesh_instance.set_meta("portal_frame", 0)
	mesh_instance.set_meta("portal_timer", 0.0)
	mesh_instance.set_meta("portal_fps", 10.0)

	portal_node.add_child(mesh_instance)

	# Add a magical light
	var light = OmniLight3D.new()
	light.light_color = Color(0.5, 0.7, 1.0)  # Blue-ish
	light.light_energy = 3.0
	light.omni_range = 5.0
	portal_node.add_child(light)

	# Add script to handle animation and billboarding
	var script_code = """
extends Node3D

func _process(delta: float) -> void:
	# Billboard - face the camera
	var camera = get_viewport().get_camera_3d()
	if camera:
		look_at(camera.global_position, Vector3.UP)

	# Animate portal texture
	var mesh = $PortalMesh as MeshInstance3D
	if mesh == null:
		return

	var textures = mesh.get_meta("portal_textures") as Array
	if textures.is_empty():
		return

	var timer = mesh.get_meta("portal_timer") + delta
	var fps = mesh.get_meta("portal_fps")
	var frame = mesh.get_meta("portal_frame")

	if timer >= 1.0 / fps:
		timer = 0.0
		frame = (frame + 1) % textures.size()
		mesh.set_meta("portal_frame", frame)
		var mat = mesh.material_override as ShaderMaterial
		if mat:
			mat.set_shader_parameter("portal_texture", textures[frame])

	mesh.set_meta("portal_timer", timer)
"""
	var script = GDScript.new()
	script.source_code = script_code
	script.reload()
	portal_node.set_script(script)

	add_child(portal_node)

	# Register with StoryManager
	if StoryManager:
		StoryManager.register_portal_sprite(portal_node)
