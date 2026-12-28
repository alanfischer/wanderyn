extends Creature
class_name Golem
## Golem Boss Enemy
##
## Large enemy that throws rocks at the player. 40 HP, roars when spotting target,
## then alternates between walking and throwing. What it decides is its brain,
## scripts/golem/golem_brain.gd, which the calculator runs too (as the C++
## native/tools/gdsub.py makes of it); this is its body: what the brain sees and does.

const Brain := preload("res://scripts/golem/golem_brain.gd")

signal rock_thrown(rock: Node3D)

const WALK_SPEED_GOLEM: float = 1.75  # 14 units/sec * 0.125 scale
const ROAR_SOUND: AudioStream = preload("res://assets/sounds/golem_roar.ogg")
const ROAR_CAPTION_SECONDS := 2.9  # its roar's animation (native/wanderyn/cast.h's golem_once_ms)
const THROW_SOUND: AudioStream = preload("res://assets/sounds/mortar.ogg")
const ROCK_IMPACT_SOUND: AudioStream = preload("res://assets/sounds/mortarhit.ogg")

var brain := Brain.new()
var rock_scene: PackedScene = null


func _ready() -> void:
	super._ready()
	walk_speed = WALK_SPEED_GOLEM
	run_speed = WALK_SPEED_GOLEM
	health = 40.0
	target_distance = Brain.ATTACK_RANGE

	# Preload rock model
	rock_scene = load("res://assets/models/Rocks/rocka.glb") as PackedScene
	brain.body = self


func _setup_collision() -> void:
	# Golem is much taller than regular creatures
	if not has_node("CollisionShape3D"):
		var collision = CollisionShape3D.new()
		var capsule = CapsuleShape3D.new()
		capsule.radius = 0.4
		capsule.height = 4.0  # Tall hitbox for better hit detection
		collision.shape = capsule
		collision.position.y = 2.0  # Center the capsule
		add_child(collision)

	collision_layer = 2  # NPC layer
	collision_mask = 3   # Collide with world (1) and other characters (2)


func _think(delta: float) -> void:
	if is_dead:
		return
	brain.think(delta)


## Roaring: the story waits for it to finish.
func roaring() -> bool:
	return brain.state == Brain.State.ROAR


# What the brain sees (golem_brain_host.gd hands each on to here).

func has_target() -> bool:
	return target != null


func distance_to_target() -> float:
	return get_distance_to_target()


func animation_over() -> bool:
	return animation_player != null and not animation_player.is_playing()


# What the brain does.

func target_player() -> void:
	target = find_player()


func stop() -> void:
	velocity.x = 0
	velocity.z = 0


func walk_toward_target() -> void:
	var direction = (target.global_position - global_position).normalized()
	direction.y = 0
	velocity.x = direction.x * walk_speed
	velocity.z = direction.z * walk_speed


func animate(anim: int) -> void:
	play_animation("walk" if anim == Brain.Anim.WALKING else "stand")


func play_once(anim: int) -> void:
	var anim_name := "roar" if anim == Brain.Anim.ROARING else "throw"
	if animation_player and animation_player.has_animation(anim_name):
		var animation = animation_player.get_animation(anim_name)
		if animation:
			animation.loop_mode = Animation.LOOP_NONE
		animation_player.stop()
		animation_player.play(anim_name)


func roar() -> void:
	_play_roar_sound()
	StoryManager.show_caption("Golem: " + StoryManager.Lines.GOLEM_ROAR, ROAR_CAPTION_SECONDS)


func throw_rock() -> void:
	_spawn_rock()


func _spawn_rock() -> void:
	if rock_scene == null or target == null:
		return

	var rock = RigidBody3D.new()
	rock.collision_layer = 4  # Projectile layer
	rock.collision_mask = 1 | 2  # World and characters
	rock.gravity_scale = 0.0  # Flies straight
	rock.linear_damp = 0.0
	rock.contact_monitor = true
	rock.max_contacts_reported = 1

	# Add model - rocks are smaller than other objects
	var model = rock_scene.instantiate()
	model.scale = Vector3(0.01, 0.01, 0.01)
	model.rotation.x = deg_to_rad(-90)
	rock.add_child(model)

	# Add collision shape
	var collision = CollisionShape3D.new()
	var sphere = SphereShape3D.new()
	sphere.radius = 0.1
	collision.shape = sphere
	rock.add_child(collision)

	# Position rock at golem's hand - original: Vector3(-20, 0, 30) in Z-up
	# Converted to Y-up: X=-20*0.025=-0.5 (left), Y=30*0.025=0.75 (up from model origin)
	# But golem is tall (3 units) and hand is raised during throw, so Y needs to be ~2.5
	# Also add forward offset since hand extends during throw animation
	var hand_offset = global_transform.basis * Vector3(-0.5, 2.5, -1.0)
	var spawn_pos = global_position + hand_offset

	# Calculate direction toward player from golem center (not hand offset) to avoid systematic miss
	var aim_origin = global_position + Vector3(0, 2.5, 0)
	var target_pos = target.global_position + Vector3(0, 0.5, 0)
	var direction = (target_pos - aim_origin).normalized()
	rock.linear_velocity = direction * 25.0  # 200 units/sec * 0.125 scale

	# Add to scene tree (global_position needs the node inside the tree)
	get_tree().root.add_child(rock)
	rock.global_position = spawn_pos

	# Play throw sound
	_play_throw_sound()

	# Connect collision signal
	rock.body_entered.connect(_on_rock_hit.bind(rock))

	# Auto-destroy after 5 seconds. Connecting to the rock's own method (not a lambda
	# capturing it) lets Godot drop the connection if a hit already freed the rock.
	get_tree().create_timer(5.0).timeout.connect(rock.queue_free)

	rock_thrown.emit(rock)


func _on_rock_hit(body: Node, rock: RigidBody3D) -> void:
	if body == self:
		return

	var impact_pos = rock.global_position

	# Deal damage if it hit the player
	if body.is_in_group("player") and body.has_method("take_damage"):
		body.take_damage(5.0, self)  # Rock does 5 damage

	# Play impact sound
	_play_rock_impact_sound(impact_pos)

	# Spawn smoke effect (original: SmokeBallHL, 16fps, scale 80, additive)
	_spawn_smoke_effect(impact_pos)

	# Destroy rock
	rock.queue_free()


func _play_roar_sound() -> void:
	_play_sound_3d(ROAR_SOUND, 6.0)


func _play_throw_sound() -> void:
	_play_sound_3d(THROW_SOUND, 3.0)


func _play_rock_impact_sound(at_position: Vector3) -> void:
	var audio = AudioStreamPlayer3D.new()
	audio.stream = ROCK_IMPACT_SOUND
	audio.volume_db = 6.0
	audio.max_distance = 30.0
	audio.bus = "SFX"
	get_tree().root.add_child(audio)
	audio.global_position = at_position
	audio.play()
	audio.finished.connect(audio.queue_free)


func _spawn_smoke_effect(at_position: Vector3) -> void:
	# SmokeBallHL: smokeBall1001 through 1013. Original scale 80 * 0.025 = 2.0
	var frames = SpriteEffect.get_frames("res://assets/sprites/SmokeBallHL/smokeBall1%03d.BMP", 13)
	SpriteEffect.spawn(get_tree().root, at_position, frames, 2.0, 16.0, 1.2, 0.8)


func _play_sound_3d(stream: AudioStream, volume: float = 0.0) -> void:
	var audio = AudioStreamPlayer3D.new()
	audio.stream = stream
	audio.volume_db = volume
	audio.max_distance = 30.0
	audio.bus = "SFX"
	add_child(audio)
	audio.play()
	audio.finished.connect(func(): audio.queue_free())


func take_damage(amount: float, attacker: Node3D = null) -> void:
	if is_dead:
		return

	# Immune until roar finishes
	if not brain.can_be_hurt():
		return

	super.take_damage(amount, attacker)

	# Play pain sound
	if health > 0:
		var sound_num = randi_range(1, 5)
		var stream = load("res://assets/sounds/monster_pain%d.ogg" % sound_num) as AudioStream
		if stream:
			_play_sound_3d(stream, 0.0)


## Dead (the health brain's, once): its fall, and it stays where it fell.
func die() -> void:
	is_dead = true
	velocity = Vector3.ZERO
	brain.fall()

	# Disable collision so player can walk through
	collision_layer = 0
	collision_mask = 0

	# Play death sound
	var stream = load("res://assets/sounds/biggun3.ogg") as AudioStream
	if stream:
		_play_sound_3d(stream, 0.0)

	# Play death animation - golem stays visible (doesn't disappear like other creatures)
	if animation_player and animation_player.has_animation("die"):
		var anim = animation_player.get_animation("die")
		if anim:
			anim.loop_mode = Animation.LOOP_NONE
		animation_player.stop()
		animation_player.play("die")


func is_attacking() -> bool:
	return brain.attacking()
