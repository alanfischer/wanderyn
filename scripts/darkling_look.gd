extends Darkling
## A darkling as Godot shows it: its scene's script, on darkling.gd, which is what it does. Here
## are its skins, animations, meteor and sounds, and who it hunts first.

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

## Its three skins (tools/model_art.py makes them, and the model), and the classic model's (Classic), whose body and head
## match.
const SKINS := {
	"darkling1": [
		"res://assets/models/Darkling/darkling1.jpg",
		"res://assets/models/Darkling/darkling2.jpg",
		"res://assets/models/Darkling/darkling3.jpg",
	],
	"darkbody": [
		"res://assets/models/classic/Darkling/darkbody1.bmp",
		"res://assets/models/classic/Darkling/darkbody2.bmp",
		"res://assets/models/classic/Darkling/darkbody3.bmp",
	],
	"darklinghead": [
		"res://assets/models/classic/Darkling/darklinghead1.bmp",
		"res://assets/models/classic/Darkling/darklinghead2.bmp",
		"res://assets/models/classic/Darkling/darklinghead3.bmp",
	],
}

## Each leg's hip, knee and ankle.
const LEGS := [["Darkling_Bip01 L Thigh", "Darkling_Bip01 L Calf", "Darkling_Bip01 L Foot"],
	["Darkling_Bip01 R Thigh", "Darkling_Bip01 R Calf", "Darkling_Bip01 R Foot"]]

## What its body is made of, dead (Ragdoll).
static var PARTS := Ragdoll.person(["Darkling_Bip01 Pelvis", "Darkling_Bip01 Spine1", "Darkling_Bip01 Neck"],
	[["Darkling_Bip01 L UpperArm", "Darkling_Bip01 L Forearm", "Darkling_Bip01 L Hand"],
	["Darkling_Bip01 R UpperArm", "Darkling_Bip01 R Forearm", "Darkling_Bip01 R Hand"]], LEGS,
	{"Darkling_Bip01 Spine1": ["Darkling_Bip01 L Clavicle", "Darkling_Bip01 R Clavicle"]})

var skeleton: Skeleton3D = null
var going := Vector3.ZERO  # how it was moving as the blow that killed it landed, and what that adds
var knocked := Vector3.ZERO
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
	skeleton = find_children("*", "Skeleton3D", true, false)[0]
	FootIK.stand(self, skeleton, LEGS)
	put_on_skin()
	start(spawn_as_meteor)


## Its skin, and what goes by the model that wears it: at first, and again if that changes (Classic).
func put_on_skin() -> void:
	CreatureLook.skin(self, SKINS, skin_index if skin_index >= 0 else randi() % 3)
	Ragdoll.measure(skeleton, PARTS)


func _anim_name(anim: int) -> String:
	return ANIMS.get(anim, "")


# Who it hunts.

func first_target() -> Node3D:
	return player() if initial_target_name == "Player" else _soldier(initial_target_name)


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


func take_damage(amount: float, attacker: Node3D) -> bool:
	going = velocity
	knocked = Ragdoll.blow_from(self, attacker)
	return super(amount, attacker)


## It falls as a body does, from the pose it is in: there is no animation of it.
func animate_once(anim: int) -> void:
	if anim == Anim.FALLING:
		animation_player.pause()
	else:
		super(anim)


func died() -> void:
	_end_meteor()
	Ragdoll.fall(self, skeleton, PARTS, world_mask, going, knocked)
