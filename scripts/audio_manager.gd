extends Node
class_name AudioManager
## Audio Manager
##
## Handles background music and ambient sounds with ducking support for dialogue.

@export var music_path: String = ""
@export var music_volume_db: float = -10.0
@export var crossfade_duration: float = 2.0
@export var ambient_sounds: Array[String] = []
@export var ambient_volume_db: float = -15.0

const DUCK_VOLUME_DB: float = -22.0
const DUCK_DURATION: float = 0.5

var music_player: AudioStreamPlayer = null
var ambient_players: Array[AudioStreamPlayer] = []
var is_ducked: bool = false
var duck_tween: Tween = null
var talking_count: int = 0


func _ready() -> void:
	add_to_group("audio_manager")
	_setup_music_player()
	if not music_path.is_empty():
		play_music(music_path)

	# Play ambient sounds
	for ambient_path in ambient_sounds:
		play_ambient(ambient_path, ambient_volume_db)


## On the web a sound plays by default as a sample, decoded whole and copied each time it starts:
## for a track of minutes that holds the game up for seconds. Music and the ambient loops stream
## instead, as everywhere else; the page mixes far enough ahead (output_latency.web) to keep them
## going through a slow frame.
func _setup_music_player() -> void:
	music_player = AudioStreamPlayer.new()
	music_player.playback_type = AudioServer.PLAYBACK_TYPE_STREAM
	music_player.bus = "Music"
	music_player.volume_db = music_volume_db
	add_child(music_player)


func play_music(path: String, fade_in: bool = true) -> void:
	var stream = load(path) as AudioStream
	if stream == null:
		push_warning("Could not load music: " + path)
		return

	if fade_in and music_player.playing:
		# Crossfade
		var tween = create_tween()
		tween.tween_property(music_player, "volume_db", -40.0, crossfade_duration)
		await tween.finished

	music_player.stream = stream
	music_player.volume_db = -40.0 if fade_in else music_volume_db
	music_player.play()

	if fade_in:
		var tween = create_tween()
		var target_volume = DUCK_VOLUME_DB if is_ducked else music_volume_db
		tween.tween_property(music_player, "volume_db", target_volume, crossfade_duration)


func stop_music(fade_out: bool = true) -> void:
	if not music_player.playing:
		return

	if fade_out:
		var tween = create_tween()
		tween.tween_property(music_player, "volume_db", -40.0, crossfade_duration)
		await tween.finished

	music_player.stop()


func play_ambient(path: String, volume_db: float = -15.0) -> AudioStreamPlayer:
	var stream = load(path) as AudioStream
	if stream == null:
		push_warning("Could not load ambient sound: " + path)
		return null

	var player = AudioStreamPlayer.new()
	player.playback_type = AudioServer.PLAYBACK_TYPE_STREAM
	player.stream = stream
	player.volume_db = volume_db
	player.bus = "Ambient"
	add_child(player)
	player.play()

	# Loop ambient sounds
	player.finished.connect(func(): player.play())

	ambient_players.append(player)
	return player


func play_sound_at(path: String, position: Vector3, volume_db: float = 0.0) -> void:
	var stream = load(path) as AudioStream
	if stream == null:
		return

	play_at(self, stream, position, volume_db)


## A sound at a place, once, by a player under parent that goes when it ends.
static func play_at(parent: Node, stream: AudioStream, at: Vector3, volume_db := 0.0, max_distance := 50.0) -> void:
	var player := AudioStreamPlayer3D.new()
	player.stream = stream
	player.volume_db = volume_db
	player.max_distance = max_distance
	player.bus = "SFX"
	parent.add_child(player)
	player.global_position = at
	player.play()
	player.finished.connect(player.queue_free)


func play_sound(path: String, volume_db: float = 0.0) -> void:
	var stream = load(path) as AudioStream
	if stream == null:
		return

	var player = AudioStreamPlayer.new()
	player.stream = stream
	player.volume_db = volume_db
	player.bus = "SFX"
	add_child(player)
	player.play()

	# Clean up when done
	player.finished.connect(func(): player.queue_free())


func duck_music() -> void:
	talking_count += 1
	if is_ducked:
		return

	is_ducked = true

	if duck_tween:
		duck_tween.kill()

	duck_tween = create_tween()
	duck_tween.tween_property(music_player, "volume_db", DUCK_VOLUME_DB, DUCK_DURATION)


func unduck_music() -> void:
	talking_count -= 1
	if talking_count > 0:
		return

	talking_count = 0  # Clamp to 0
	if not is_ducked:
		return

	is_ducked = false

	if duck_tween:
		duck_tween.kill()

	duck_tween = create_tween()
	duck_tween.tween_property(music_player, "volume_db", music_volume_db, DUCK_DURATION)


func increase_talking_count() -> void:
	duck_music()


func decrease_talking_count() -> void:
	unduck_music()
