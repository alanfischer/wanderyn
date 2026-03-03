extends Node3D
## Resource Viewer for Wanderyn
##
## A simple viewer to browse and test all converted wanderyn assets.
## Controls:
##   1 - View models
##   2 - View sprites
##   3 - View textures
##   4 - Play music
##   5 - Play sounds
##   Left/Right - Navigate items
##   Space - Play animation (models) / Play sound
##   Mouse - Rotate camera around model
##   Scroll - Zoom

enum ViewMode { MODELS, SPRITES, TEXTURES, MUSIC, SOUNDS }

var current_mode: ViewMode = ViewMode.MODELS
var current_index: int = 0
var current_items: Array = []
var loaded_node: Node = null

var camera_distance: float = 3.0
var camera_yaw: float = 0.0
var camera_pitch: float = 0.3

@onready var camera: Camera3D = $Camera3D
@onready var info_label: Label = %InfoLabel
@onready var audio_player: AudioStreamPlayer = $AudioPlayer


func _ready() -> void:
	Input.mouse_mode = Input.MOUSE_MODE_CAPTURED
	scan_assets()
	switch_mode(ViewMode.MODELS)


func _input(event: InputEvent) -> void:
	if event is InputEventKey and event.pressed:
		match event.keycode:
			KEY_1:
				switch_mode(ViewMode.MODELS)
			KEY_2:
				switch_mode(ViewMode.SPRITES)
			KEY_3:
				switch_mode(ViewMode.TEXTURES)
			KEY_4:
				switch_mode(ViewMode.MUSIC)
			KEY_5:
				switch_mode(ViewMode.SOUNDS)
			KEY_LEFT:
				navigate(-1)
			KEY_RIGHT:
				navigate(1)
			KEY_SPACE:
				play_current()
			KEY_ESCAPE:
				if Input.mouse_mode == Input.MOUSE_MODE_CAPTURED:
					Input.mouse_mode = Input.MOUSE_MODE_VISIBLE
				else:
					Input.mouse_mode = Input.MOUSE_MODE_CAPTURED

	if event is InputEventMouseMotion and Input.mouse_mode == Input.MOUSE_MODE_CAPTURED:
		camera_yaw -= event.relative.x * 0.005
		camera_pitch -= event.relative.y * 0.005
		camera_pitch = clamp(camera_pitch, -1.5, 1.5)
		update_camera()

	if event is InputEventMouseButton:
		if event.button_index == MOUSE_BUTTON_WHEEL_UP:
			camera_distance = max(1.0, camera_distance - 0.5)
			update_camera()
		elif event.button_index == MOUSE_BUTTON_WHEEL_DOWN:
			camera_distance = min(20.0, camera_distance + 0.5)
			update_camera()


func update_camera() -> void:
	var x = camera_distance * cos(camera_pitch) * sin(camera_yaw)
	var y = camera_distance * sin(camera_pitch) + 1.0
	var z = camera_distance * cos(camera_pitch) * cos(camera_yaw)
	camera.position = Vector3(x, y, z)
	camera.look_at(Vector3(0, 1, 0))


var model_files: Array = []
var sprite_files: Array = []
var texture_files: Array = []
var music_files: Array = []
var sound_files: Array = []


func scan_assets() -> void:
	# Scan for all asset types
	model_files = scan_directory("res://assets/models", ["glb", "gltf"])
	sprite_files = scan_directory("res://assets/sprites", ["tres"])
	texture_files = scan_directory("res://assets/textures", ["bmp", "png", "jpg"])
	music_files = scan_directory("res://assets/music", ["ogg", "wav", "mp3"])
	sound_files = scan_directory("res://assets/sounds", ["ogg", "wav", "mp3"])

	# Also include voices in sounds
	var voice_files = scan_directory("res://assets/voices", ["ogg", "wav", "mp3"])
	sound_files.append_array(voice_files)

	print("Found assets:")
	print("  Models: ", model_files.size())
	print("  Sprites: ", sprite_files.size())
	print("  Textures: ", texture_files.size())
	print("  Music: ", music_files.size())
	print("  Sounds: ", sound_files.size())


func scan_directory(path: String, extensions: Array) -> Array:
	var files: Array = []
	var dir = DirAccess.open(path)
	if dir:
		scan_dir_recursive(dir, path, extensions, files)
	return files


func scan_dir_recursive(dir: DirAccess, base_path: String, extensions: Array, files: Array) -> void:
	dir.list_dir_begin()
	var file_name = dir.get_next()
	while file_name != "":
		var full_path = base_path + "/" + file_name
		if dir.current_is_dir() and not file_name.begins_with("."):
			var subdir = DirAccess.open(full_path)
			if subdir:
				scan_dir_recursive(subdir, full_path, extensions, files)
		else:
			var ext = file_name.get_extension().to_lower()
			if ext in extensions:
				files.append(full_path)
		file_name = dir.get_next()
	dir.list_dir_end()


func switch_mode(mode: ViewMode) -> void:
	current_mode = mode
	current_index = 0

	match mode:
		ViewMode.MODELS:
			current_items = model_files
		ViewMode.SPRITES:
			current_items = sprite_files
		ViewMode.TEXTURES:
			current_items = texture_files
		ViewMode.MUSIC:
			current_items = music_files
		ViewMode.SOUNDS:
			current_items = sound_files

	load_current()
	update_info()


func navigate(direction: int) -> void:
	if current_items.is_empty():
		return
	current_index = (current_index + direction) % current_items.size()
	if current_index < 0:
		current_index = current_items.size() - 1
	load_current()
	update_info()


func load_current() -> void:
	# Clear previous
	if loaded_node:
		loaded_node.queue_free()
		loaded_node = null

	if current_items.is_empty():
		return

	var path = current_items[current_index]

	match current_mode:
		ViewMode.MODELS:
			load_model(path)
		ViewMode.SPRITES:
			load_sprite(path)
		ViewMode.TEXTURES:
			load_texture(path)
		ViewMode.MUSIC, ViewMode.SOUNDS:
			# Audio doesn't need visual loading
			pass


func load_model(path: String) -> void:
	var scene = load(path)
	if scene:
		loaded_node = scene.instantiate()
		add_child(loaded_node)

		# Center and scale the model
		var aabb = get_combined_aabb(loaded_node)
		var size = aabb.size.length()
		if size > 0:
			var scale_factor = 2.0 / size
			loaded_node.scale = Vector3.ONE * scale_factor
			loaded_node.position = -aabb.get_center() * scale_factor


func get_combined_aabb(node: Node) -> AABB:
	var aabb = AABB()
	var first = true

	for child in node.get_children():
		if child is MeshInstance3D:
			var mesh_aabb = child.get_aabb()
			if first:
				aabb = mesh_aabb
				first = false
			else:
				aabb = aabb.merge(mesh_aabb)

		var child_aabb = get_combined_aabb(child)
		if child_aabb.size != Vector3.ZERO:
			if first:
				aabb = child_aabb
				first = false
			else:
				aabb = aabb.merge(child_aabb)

	return aabb


func load_sprite(path: String) -> void:
	var sprite_frames = load(path) as SpriteFrames
	if sprite_frames:
		var sprite = AnimatedSprite3D.new()
		sprite.sprite_frames = sprite_frames
		sprite.play("default")
		sprite.pixel_size = 0.01
		add_child(sprite)
		loaded_node = sprite


func load_texture(path: String) -> void:
	var texture = load(path) as Texture2D
	if texture:
		var sprite = Sprite3D.new()
		sprite.texture = texture
		sprite.pixel_size = 0.01
		add_child(sprite)
		loaded_node = sprite


func play_current() -> void:
	if current_items.is_empty():
		return

	var path = current_items[current_index]

	match current_mode:
		ViewMode.MODELS:
			# Try to play animation
			if loaded_node:
				var anim_player = loaded_node.get_node_or_null("AnimationPlayer")
				if anim_player and anim_player.get_animation_list().size() > 0:
					var anim_name = anim_player.get_animation_list()[0]
					anim_player.play(anim_name)
		ViewMode.MUSIC, ViewMode.SOUNDS:
			var stream = load(path)
			if stream:
				audio_player.stream = stream
				audio_player.play()


func update_info() -> void:
	var mode_name = ""
	match current_mode:
		ViewMode.MODELS:
			mode_name = "Models"
		ViewMode.SPRITES:
			mode_name = "Sprites"
		ViewMode.TEXTURES:
			mode_name = "Textures"
		ViewMode.MUSIC:
			mode_name = "Music"
		ViewMode.SOUNDS:
			mode_name = "Sounds"

	var item_name = "None"
	if not current_items.is_empty():
		item_name = current_items[current_index].get_file()

	info_label.text = "%s [%d/%d]: %s\nLeft/Right: Navigate | Space: Play | 1-5: Switch mode" % [
		mode_name,
		current_index + 1,
		current_items.size(),
		item_name
	]
