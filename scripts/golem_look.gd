extends Golem
## The golem as Godot shows it: its scene's script, on golem.gd, which is what it does. Here are
## its animations, its sounds, and the rocks it throws, in the air.

const ROAR_SOUND: AudioStream = preload("res://assets/sounds/golem_roar.ogg")
const ROAR_CAPTION_SECONDS := 2.9  # its roar's animation (native/wanderyn/cast.h's golem_look)
const THROW_SOUND: AudioStream = preload("res://assets/sounds/mortar.ogg")
const ROCK_IMPACT_SOUND: AudioStream = preload("res://assets/sounds/mortarhit.ogg")
const DEATH_SOUND: AudioStream = preload("res://assets/sounds/biggun3.ogg")
const ROCK_SCENE: PackedScene = preload("res://assets/models/Rocks/rocka.glb")
const ROCK_DAMAGE := 5.0
const ROCK_LIFE := 5.0

const ANIMS := {
	Anim.STANDING: "stand",
	Anim.WALKING: "walk",
	Anim.ROARING: "roar",
	Anim.THROWING: "throw",
	Anim.FALLING: "die",
}


func _init() -> void:
	# Much taller than other creatures
	hull_radius = 0.4
	hull_height = 4.0


func _ready() -> void:
	super()
	start()


func _anim_name(anim: int) -> String:
	return ANIMS.get(anim, "")


func roar() -> void:
	CreatureLook.sound(self, ROAR_SOUND, 6.0, 30.0)
	StoryManager.show_caption("Golem: " + StoryManager.Lines.GOLEM_ROAR, ROAR_CAPTION_SECONDS)


func launch_rock(from: Vector3, at_velocity: Vector3) -> void:
	var rock := RigidBody3D.new()
	rock.collision_layer = 4  # Projectile layer
	rock.collision_mask = 1 | 2  # World and characters
	rock.gravity_scale = 0.0  # Flies straight
	rock.linear_damp = 0.0
	rock.contact_monitor = true
	rock.max_contacts_reported = 1

	# Rocks are smaller than other objects
	var model := ROCK_SCENE.instantiate() as Node3D
	model.scale = Vector3(0.01, 0.01, 0.01)
	model.rotation.x = deg_to_rad(-90)
	rock.add_child(model)

	var collision := CollisionShape3D.new()
	var sphere := SphereShape3D.new()
	sphere.radius = 0.1
	collision.shape = sphere
	rock.add_child(collision)

	rock.linear_velocity = at_velocity
	# Add to scene tree (global_position needs the node inside the tree)
	get_tree().root.add_child(rock)
	rock.global_position = from
	CreatureLook.sound(self, THROW_SOUND, 3.0, 30.0)

	rock.body_entered.connect(_on_rock_hit.bind(rock))
	# Connecting to the rock's own method (not a lambda capturing it) lets Godot drop the
	# connection if a hit already freed the rock.
	get_tree().create_timer(ROCK_LIFE).timeout.connect(rock.queue_free)


func _on_rock_hit(body: Node, rock: RigidBody3D) -> void:
	if body == self:
		return
	if body.is_in_group("player") and body.has_method("take_damage"):
		body.take_damage(ROCK_DAMAGE, self)

	var at := rock.global_position
	AudioManager.play_at(get_tree().root, ROCK_IMPACT_SOUND, at, 6.0, 30.0)
	# SmokeBallHL: smokeBall1001 through 1013, 16fps, additive. Original scale 80 * 0.025 = 2.0
	var frames := SpriteEffect.get_frames("res://assets/sprites/SmokeBallHL/smokeBall1%03d.BMP", 13)
	SpriteEffect.spawn(get_tree().root, at, frames, 2.0, 16.0, 1.2, 0.8)
	rock.queue_free()


func pained() -> void:
	CreatureLook.pain(self, 30.0)


func died() -> void:
	CreatureLook.sound(self, DEATH_SOUND, 0.0, 30.0)
