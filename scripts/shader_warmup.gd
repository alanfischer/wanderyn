extends RefCounted
## Compiles a level's shaders as it loads, so none is left to compile in the middle of the game.
##
## The Compatibility renderer (the browser's) compiles a version of a shader the first time
## something is drawn with it, and holds the frame up until it is done. Which version depends on
## what lights the thing: the sea, one mesh to the horizon, takes another as soon as a fire comes
## into view. So everything the level draws with is drawn once here, on a speck, with no lamp near,
## with one, and with two that cast shadows, off screen in a world of its own, under the level's
## own sky and sun, which are part of the version too.
##
## A headset draws both eyes at once, with versions of their own: there the specks are in the level itself, far
## enough ahead of the eyes, and too small, to be noticed.
##
## The rain and snow are left out: they come only when called for.

const SPACING := 10.0
const LAMP_RANGE := 2.0
const AHEAD := 20.0  # in a headset, metres
const SPECK := 0.004


static func run(level: Node3D, weather: Node) -> void:
	if RenderingServer.get_current_rendering_method() != "gl_compatibility" \
			or DisplayServer.get_name() == "headless":
		return
	# The ground cover is laid, and the frogs and the materials' cloud-shaded twins are in, by now.
	for i in 3:
		await level.get_tree().physics_frame
	await level.get_tree().process_frame
	if not level.is_inside_tree():
		return

	var view: Node = _before_the_eyes(level) if VR.active else _off_screen(level)
	var lamps := [[], [_lamp(false)]]
	if not Quality.low():  # no fire casts shadows on a phone (scripts/flame.gd)
		lamps.append([_lamp(true), _lamp(true)])  # the second's is another version again
	var speck := QuadMesh.new()
	if VR.active:
		speck.size = Vector2.ONE * SPECK
	var many := MultiMesh.new()
	many.transform_format = MultiMesh.TRANSFORM_3D
	many.use_custom_data = true
	many.use_colors = true
	many.mesh = speck
	many.instance_count = 1
	many.set_instance_transform(0, Transform3D.IDENTITY)
	var materials := _materials(level, weather)
	for i in lamps.size():
		var at := Vector3((i - 1) * SPACING, 0.0, 0.0)
		for lamp: OmniLight3D in lamps[i]:
			lamp.position = at + Vector3(0.0, 0.0, 1.0)
			view.add_child(lamp)
		for key: Array in materials:
			var drawn: GeometryInstance3D
			if key[1]:
				drawn = MultiMeshInstance3D.new()
				drawn.multimesh = many
			else:
				drawn = MeshInstance3D.new()
				drawn.mesh = speck
			drawn.material_override = materials[key]
			drawn.layers = key[2]
			drawn.position = at
			view.add_child(drawn)
	if view is SubViewport:
		level.add_child(view)
	await RenderingServer.frame_post_draw
	await RenderingServer.frame_post_draw
	if is_instance_valid(view):
		view.queue_free()


static func _before_the_eyes(level: Node3D) -> Node3D:
	var stage := Node3D.new()
	stage.name = "ShaderWarmup"
	stage.position.z = -AHEAD
	level.get_viewport().get_camera_3d().add_child(stage)
	return stage


static func _off_screen(level: Node3D) -> SubViewport:
	var view := SubViewport.new()
	view.name = "ShaderWarmup"
	view.size = Vector2i(8, 8)
	view.own_world_3d = true
	view.render_target_update_mode = SubViewport.UPDATE_ALWAYS
	var camera := Camera3D.new()
	camera.projection = Camera3D.PROJECTION_ORTHOGONAL
	camera.size = SPACING * 4.0
	camera.position.z = 10.0
	camera.environment = level.get_world_3d().environment
	view.add_child(camera)
	for sun: DirectionalLight3D in level.find_children("*", "DirectionalLight3D", true, false):
		if sun.is_visible_in_tree() and sun.get_world_3d() == level.get_world_3d():
			view.add_child(sun.duplicate(0))
	return view


static func _lamp(shadows: bool) -> OmniLight3D:
	var lamp := OmniLight3D.new()
	lamp.omni_range = LAMP_RANGE
	lamp.shadow_enabled = shadows
	return lamp


## One material for each shader the level draws with, by [shader, whether it is instanced, its
## render layers], as the sun leaves out the maps' layer. A StandardMaterial3D does not say which
## shader it shares, so each stands for itself.
static func _materials(level: Node3D, weather: Node) -> Dictionary:
	var found := {[SpriteEffect.shader(), false, 1]: _with(SpriteEffect.shader())}
	for node in level.find_children("*", "GeometryInstance3D", true, false):
		if weather and weather.is_ancestor_of(node):
			continue
		if node.get_world_3d() != level.get_world_3d():
			continue  # the sky's light probe
		var used: Array[Material] = []
		if node.material_override:
			used.append(node.material_override)
		elif node is MeshInstance3D:
			for i in node.get_surface_override_material_count():
				used.append(node.get_active_material(i))
		for material in used:
			if material:
				var shader: Resource = material.shader if material is ShaderMaterial else material
				found[[shader, node is MultiMeshInstance3D or node is GPUParticles3D, node.layers]] = material
	return found


static func _with(shader: Shader) -> ShaderMaterial:
	var material := ShaderMaterial.new()
	material.shader = shader
	return material
