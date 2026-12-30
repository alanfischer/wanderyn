// Made by lite-godot's tools/gdsub.py from scripts/darkling.gd, on scripts/creature.gd, whose host is addons/lite/actor.gd: edit
// those, not this. gdsub.py --check says whether it is up to date.
//
// A darkling: waits unseen till someone comes near, falls from the sky as a meteor and rolls at them,
// stands up, then chases, strikes and leaps. One copy for every build, as creature.gd: Godot runs this
// file as it is, and the GBA and the calculator its C++ (native/wanderyn/darkling_gen.h). How it looks and
// sounds in Godot is darkling_look.gd's.
#pragma once
#include <stdint.h>

namespace darkling {

// What everyone is, by their kind().
enum Kind : uint8_t {
	PLAYER = 0,
	SOLDIER = 1,
	DARKLING = 2,
	GOLEM = 3,
	FROG = 4,
};
constexpr int Kind_size = 5;
constexpr const char * Kind_names[] = { "PLAYER", "SOLDIER", "DARKLING", "GOLEM", "FROG" };

// What a creature can be seen doing: animate() loops one, animate_once() plays one through.
enum Anim : uint8_t {
	STANDING = 0,
	WALKING = 1,
	RUNNING = 2,
	CHARGING = 3,
	TALKING = 4,
	ROLLING = 5,
	STANDING_UP = 6,
	STRIKING = 7,
	LEAPING = 8,
	ROARING = 9,
	THROWING = 10,
	FALLING = 11,
};
constexpr int Anim_size = 12;
constexpr const char * Anim_names[] = { "STANDING", "WALKING", "RUNNING", "CHARGING", "TALKING", "ROLLING", "STANDING_UP", "STRIKING", "LEAPING", "ROARING", "THROWING", "FALLING" };

// What it is doing.
enum State : uint8_t {
	SPAWN = 0,
	WAIT = 1,
	ROLL = 2,
	ROLL_TO_STAND = 3,
	IDLE = 4,
	CHASE = 5,
	ATTACK = 6,
	JUMP = 7,
};
constexpr int State_size = 8;
constexpr const char * State_names[] = { "SPAWN", "WAIT", "ROLL", "ROLL_TO_STAND", "IDLE", "CHASE", "ATTACK", "JUMP" };

template <typename Host> struct Darkling : Host {
	using real = typename Host::real;
	using vec = typename Host::vec;
	using node = typename Host::node;
	using Host::Host;

	static constexpr real HURT_WAIT = Host::lit(0.5); // no blow lands for this long after one
	static constexpr real TOUCH_DAMAGE = Host::lit(1.0); // by whoever is attacking() and touches it
	static constexpr real GONE_AFTER = Host::lit(5.0); // a body lies this long
	static constexpr real TURN_SPEED = Host::lit(5.0);
	static constexpr vec EYES = vec::make(Host::lit(0.0), Host::lit(0.5), Host::lit(0.0)); // over its feet, to see and be seen by
	static constexpr real HEALTH = Host::lit(2.0);
	static constexpr real WALK_SPEED = Host::lit(1.75); // 14 of the original's units a second * 0.125
	static constexpr real DETECTION = Host::lit(5.5); // notices from this far, and gives up past it unseen
	static constexpr real NEAR = Host::lit(2.0); // wakes this near, seen or not
	static constexpr real SPAWN_ABOVE = Host::lit(10.0); // it falls from this far over where it waited
	static constexpr real SPAWN_ASIDE = Host::lit(5.0); // and this far to one side
	static constexpr real ROLL_SPEED = Host::lit(20.0);
	static constexpr real ROLL_DIVE = Host::lit(0.3); // of its way is down, at least
	static constexpr real ROLL_DAMAGE = Host::lit(1.0);
	static constexpr real ROLL_TIMEOUT = Host::lit(3.0); // a roll ends by this long
	static constexpr real LANDED = Host::lit(0.5); // a roll ends this near its spawn's height
	static constexpr real BOUNCE = Host::lit(2.0); // back from what it hit
	static constexpr real ATTACK_RANGE = Host::lit(1.5); // strikes this near (60 of the original's units)
	static constexpr real JUMP_MIN = Host::lit(1.5); // leaps from this far
	static constexpr real JUMP_MAX = Host::lit(1.75); // to this far
	static constexpr real LEAP_SPEED = Host::lit(5.25); // three times its walk
	static constexpr real LEAP_RISE = Host::lit(4.0);
	static constexpr real STRIKE_REACH = Host::lit(2.25); // a blow lands this near, its range and a half
	static constexpr real STRIKE_AT = Host::lit(0.5); // a strike lands this far into its animation
	static constexpr real STRIKE_DAMAGE = Host::lit(1.0);

	real health = Host::lit(1.0);
	bool is_dead = false;
	real hurt_wait = Host::lit(0.0);
	real dead_for = Host::lit(0.0);
	node target = node {};
	State doing = State::SPAWN;
	bool act_normal = false; // hunting: after landing, or once roused
	vec spawn = vec::make(Host::lit(0.0), Host::lit(0.0), Host::lit(0.0));
	real roll_time = Host::lit(0.0);
	bool rising = false;
	bool has_landed = false; // never rolls again
	bool jump_started = false;
	bool was_in_air = false;
	bool attack_started = false;
	bool attack_hit = false;

	// --- scripts/creature.gd's

	void tick(real dt) {
		if (is_dead) {
			lie(dt);
			return;
		}
		if (hurt_wait > Host::lit(0.0)) {
			hurt_wait -= dt;
		}
		think(dt);
		this->move(dt);
		feel_touches();
	}

	// Hurt by whoever is attacking and touches it, but its own kind.
	void feel_touches() {
		int32_t others = this->touched();
		for (int32_t i = 0; i < others; ++i) {
			node who = this->touched_at(i);
			if (this->kind_of(who) != kind() && this->attacks(who)) {
				take_damage(TOUCH_DAMAGE, who);
				return;
			}
		}
	}

	// A blow: true if it landed. It turns on whoever struck it.
	bool take_damage_in_Creature(real amount, node attacker) {
		if (is_dead || hurt_wait > Host::lit(0.0)) {
			return false;
		}
		health -= amount;
		hurt_wait = HURT_WAIT;
		if (health <= Host::lit(0.0)) {
			die();
			return true;
		}
		if (attacker != node {}) {
			target = attacker;
		}
		this->pained();
		return true;
	}

	void die() {
		is_dead = true;
		this->velocity = vec::make(Host::lit(0.0), Host::lit(0.0), Host::lit(0.0));
		this->solid = false;
		this->animate_once(Anim::FALLING);
		this->died();
	}

	// Dead, till it is gone.
	void lie(real dt) {
		dead_for += dt;
		if (dead_for >= GONE_AFTER) {
			this->leave();
		}
	}

	// The way from its feet to someone's.
	vec way_to(node who) {
		return this->place_of(who) - this->global_position;
	}

	// How far someone is, across the ground.
	real distance_to(node who) {
		return this->flat(way_to(who)).length();
	}

	bool sees(node who) {
		return this->clear_line(this->global_position + EYES, this->place_of(who) + EYES);
	}

	void face(node who, real dt) {
		this->turn_toward(way_to(who), TURN_SPEED, dt);
	}

	// Across the ground at a velocity; its rise or fall stays its own.
	void go(vec across) {
		this->velocity = this->velocity + (this->flat(across) - this->flat(this->velocity));
	}

	void stop() {
		this->velocity = this->velocity - this->flat(this->velocity);
	}

	// --- scripts/darkling.gd's

	int32_t kind() {
		return Kind::DARKLING;
	}

	// Where it stands now: from the sky (it waits hidden), or standing there.
	void start(bool from_sky) {
		health = HEALTH;
		spawn = this->global_position;
		if (from_sky) {
			doing = State::SPAWN;
		} else {
			doing = State::IDLE;
			act_normal = true;
		}
	}

	void think(real dt) {
		if (!this->here(target)) {
			target = node {};
		}
		if (act_normal && target == node {}) {
			target = this->player();
		}
		switch (doing) {
		case State::SPAWN: {
			doing = State::WAIT;
			break;
		}
		case State::WAIT: {
			waiting();
			break;
		}
		case State::ROLL: {
			rolling(dt);
			break;
		}
		case State::ROLL_TO_STAND: {
			getting_up();
			break;
		}
		case State::IDLE: {
			idling(dt);
			break;
		}
		case State::CHASE: {
			chasing(dt);
			break;
		}
		case State::ATTACK: {
			striking();
			break;
		}
		case State::JUMP: {
			leaping();
			break;
		}
		default:
			break;
		}
	}

	// Its roll, strike and leap hurt whoever they touch.
	bool attacking() {
		return doing == State::ROLL || doing == State::ATTACK || doing == State::JUMP;
	}

	// Darklings don't hurt each other.
	bool take_damage(real amount, node attacker) {
		if (this->kind_of(attacker) == Kind::DARKLING) {
			return false;
		}
		return take_damage_in_Creature(amount, attacker);
	}

	// Hidden, till its target (the one it was given, or the nearest) comes near.
	void waiting() {
		this->velocity = vec::make(Host::lit(0.0), Host::lit(0.0), Host::lit(0.0));
		this->visible = false;
		this->solid = false;
		choose_target();
		if (target != node {} && this->flat(this->place_of(target) - spawn).length() < DETECTION) {
			start_roll();
		}
	}

	// The one it was given, or failing that the one it has, or the nearest of its prey.
	void choose_target() {
		node first = this->first_target();
		if (first != node {}) {
			target = first;
		}
		if (target != node {}) {
			return;
		}
		real nearest = Host::lit(0.0);
		for (int32_t i = 0; i < this->prey(); ++i) {
			node who = this->prey_at(i);
			if (who != node {}) {
				real away = distance_to(who);
				if (target == node {} || away < nearest) {
					nearest = away;
					target = who;
				}
			}
		}
	}

	// Shown, over its spawn and off to one side, and falling its own way.
	void start_roll() {
		if (has_landed) {
			doing = State::CHASE;
			return;
		}
		this->visible = true;
		this->solid = true;
		real x = this->random(-Host::lit(1.0), Host::lit(1.0));
		real z = this->random(-Host::lit(1.0), Host::lit(1.0));
		this->global_position = spawn + vec::make(x, Host::lit(0.0), z).normalized() * SPAWN_ASIDE + vec::make(Host::lit(0.0), Host::lit(1.0), Host::lit(0.0)) * SPAWN_ABOVE;
		this->weightless = true;
		this->become_meteor();
		roll_time = Host::lit(0.0);
		doing = State::ROLL;
	}

	void rolling(real dt) {
		roll_time += dt;
		if (target == node {}) {
			end_roll();
			return;
		}
		vec way = way_to(target).normalized();
		if (way.get_y() > -ROLL_DIVE) {
			way = (this->flat(way) + vec::make(Host::lit(0.0), Host::lit(-1.0), Host::lit(0.0)) * ROLL_DIVE).normalized();
		}
		this->velocity = way * ROLL_SPEED;
		this->animate(Anim::ROLLING);
		if (rolled_into_something() || this->global_position.get_y() - spawn.get_y() <= LANDED || roll_time > ROLL_TIMEOUT) {
			end_roll();
		}
	}

	// Met the ground, a wall or someone; and any of its prey it met is hurt.
	bool rolled_into_something() {
		int32_t others = this->touched();
		for (int32_t i = 0; i < others; ++i) {
			node who = this->touched_at(i);
			if (this->kind_of(who) == Kind::PLAYER || this->kind_of(who) == Kind::SOLDIER) {
				this->hurt(who, ROLL_DAMAGE);
			}
		}
		return others > 0 || this->on_floor || this->on_wall();
	}

	void end_roll() {
		this->crash();
		this->weightless = false;
		this->velocity = this->flat(-this->velocity.normalized()) * BOUNCE;
		roll_time = Host::lit(0.0);
		rising = false;
		doing = State::ROLL_TO_STAND;
	}

	void getting_up() {
		if (!rising) {
			rising = true;
			this->animate_once(Anim::STANDING_UP);
			return;
		}
		if (this->animation_over()) {
			has_landed = true;
			act_normal = true;
			doing = State::CHASE;
		}
	}

	void idling(real dt) {
		stop();
		this->animate(Anim::STANDING);
		if (target == node {}) {
			return;
		}
		face(target, dt);
		if (act_normal || distance_to(target) < NEAR || sees(target)) {
			act_normal = true;
			doing = State::CHASE;
		}
	}

	void chasing(real dt) {
		if (target == node {}) {
			doing = State::IDLE;
			return;
		}
		real away = distance_to(target);
		face(target, dt);
		if (away > DETECTION && !sees(target)) {
			act_normal = false;
			doing = State::IDLE;
			return;
		}
		if (away < ATTACK_RANGE) {
			doing = State::ATTACK;
			return;
		}
		if (away >= JUMP_MIN && away < JUMP_MAX) {
			doing = State::JUMP;
			return;
		}
		go(this->flat(way_to(target)).normalized() * WALK_SPEED);
		this->animate(Anim::WALKING);
	}

	void striking() {
		stop();
		if (!attack_started) {
			attack_started = true;
			attack_hit = false;
			this->animate_once(Anim::STRIKING);
			this->swing();
			return;
		}
		if (!attack_hit && this->animation_time() > STRIKE_AT) {
			attack_hit = true;
			hurt_target();
		}
		if (this->animation_over()) {
			attack_started = false;
			doing = State::CHASE;
		}
	}

	void leaping() {
		if (!jump_started) {
			jump_started = true;
			was_in_air = false;
			attack_hit = false;
			this->animate_once(Anim::LEAPING);
			if (target != node {}) {
				this->velocity = this->flat(way_to(target).normalized()) * LEAP_SPEED + vec::make(Host::lit(0.0), Host::lit(1.0), Host::lit(0.0)) * LEAP_RISE;
			}
			return;
		}
		if (!this->on_floor) {
			was_in_air = true;
		}
		if (was_in_air && this->on_floor) {
			if (!attack_hit) {
				attack_hit = true;
				hurt_target();
			}
			jump_started = false;
			was_in_air = false;
			doing = State::CHASE;
		}
	}

	// Its target, if a blow reaches them.
	void hurt_target() {
		if (target != node {} && way_to(target).length() < STRIKE_REACH) {
			this->hurt(target, STRIKE_DAMAGE);
		}
	}
};

} // namespace darkling
