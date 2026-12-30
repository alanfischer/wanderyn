extends Darkling
## A darkling as Godot shows it: its scene's script, on darkling.gd, which is what it does. Here
## are its skins, animations, meteor and sounds, and who there is for it to hunt.

@export_group("Darkling")
@export var spawn_as_meteor: bool = true  # If true, spawn from sky as meteor
@export var initial_target_name: String = ""  # Name of initial target (Bob, Jeff, Fred, or Player)
@export var skin_index: int = -1  # -1 = random, 0-2 = specific skin (from entity "body" property)

const METEOR_SCENE: PackedScene = preload("res://assets/models/Meteor/meteor.glb")
const RUMBLE_SOUND: AudioStream = preload("res://assets/sounds/rocketrumble1.ogg")
const IMPACT_SOUND: AudioStream = preload("res://assets/sounds/mortarhit.ogg")
const ATTACK_SOUND: AudioStream = preload("res://assets/sounds/golem_attack2.ogg")

const ANIMS := {
	Anim.STANDING: "idle",
	Anim.WALKING: "walk",
	Anim.ROLLING: "roll",
	Anim.STANDING_UP: "rollToStand",
	Anim.STRIKING: "attack1",
	Anim.LEAPING: "attack2",
}

## Three coordinated skins: body and head match by index.
const SKINS := {
	"darkbody": [
		"res://assets/models/Darkling/darkbody1.bmp",
		"res://assets/models/Darkling/darkbody2.bmp",
		"res://assets/models/Darkling/darkbody3.bmp"
	],
	"darklinghead": [
		"res://assets/models/Darkling/darklinghead1.bmp",
		"res://assets/models/Darkling/darklinghead2.bmp",
		"res://assets/models/Darkling/darklinghead3.bmp"
	]
}

const SOLDIERS: Array[String] = ["Bob", "Jeff", "Fred"]

var meteor_effect: MeshInstance3D = null
var rumble_audio: AudioStreamPlayer3D = null


## wanderyn_monster_darkling: body is its skin, and only body 1 falls from the sky
## (Darkling.cpp:219-222); target is who it goes for first.
func setup(ent: Dictionary) -> void:
	skin_index = int(ent.get("body", "-1"))
	spawn_as_meteor = skin_index == 1
	initial_target_name = ent.get("target", "Player")


func _ready() -> void:
	super()
	CreatureLook.skin(self, SKINS, skin_index if skin_index >= 0 else randi() % 3)
	start(spawn_as_meteor)


func _anim_name(anim: int) -> String:
	if anim == Anim.FALLING:
		return "dieBackward" if randf() > 0.5 else "dieForward"
	return ANIMS.get(anim, "")


# Who it hunts.

func first_target() -> Node3D:
	return player() if initial_target_name == "Player" else _soldier(initial_target_name)


func prey() -> int:
	return 1 + SOLDIERS.size()


func prey_at(i: int) -> Node3D:
	return player() if i == 0 else _soldier(SOLDIERS[i - 1])


## A soldier alive, from the StoryManager (by its path, so that a scene loaded without the game's
## autoloads, as native/tools/render_sprites.gd does, still loads this).
func _soldier(soldier_name: String) -> Node3D:
	var story_manager := get_node_or_null(^"/root/StoryManager")
	if story_manager == null:
		return null
	var soldier = story_manager.soldiers.get(soldier_name)
	return soldier if here(soldier) else null


# How it looks and sounds.

func become_meteor() -> void:
	meteor_effect = METEOR_SCENE.instantiate() as MeshInstance3D
	if meteor_effect:
		meteor_effect.scale = Vector3(0.025, 0.025, 0.025)
		meteor_effect.transparency = 0.4
		add_child(meteor_effect)

	rumble_audio = AudioStreamPlayer3D.new()
	# Restarted as it ends, so streamed: as a web sample it is copied whole each time (see AudioManager).
	rumble_audio.playback_type = AudioServer.PLAYBACK_TYPE_STREAM
	rumble_audio.stream = RUMBLE_SOUND
	rumble_audio.volume_db = 6.0
	rumble_audio.max_distance = 30.0
	rumble_audio.bus = "SFX"
	add_child(rumble_audio)
	rumble_audio.play()
	rumble_audio.finished.connect(rumble_audio.play)


func crash() -> void:
	CreatureLook.sound(self, IMPACT_SOUND, 6.0, 30.0)
	_end_meteor()


func _end_meteor() -> void:
	if meteor_effect:
		meteor_effect.queue_free()
		meteor_effect = null
	if rumble_audio:
		rumble_audio.stop()
		rumble_audio.queue_free()
		rumble_audio = null


func swing() -> void:
	CreatureLook.sound(self, ATTACK_SOUND)


func pained() -> void:
	CreatureLook.pain(self)


func died() -> void:
	_end_meteor()
