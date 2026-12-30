// Made by lite-godot's tools/gdsub.py from scripts/golem.gd, on scripts/creature.gd, whose host is addons/lite/actor.gd: edit
// those, not this. gdsub.py --check says whether it is up to date.
//
// The golem: stands till the player comes near, roars, then walks at them and, once close enough,
// throws rocks, a throw every two seconds at most; and it can't be hurt till its roar is over. One copy
// for every build, as creature.gd: Godot runs this file as it is, and the GBA and the calculator its C++
// (native/wanderyn/golem_gen.h). How it looks and sounds in Godot is golem_look.gd's.
#pragma once
#include <stdint.h>

namespace golem {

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
	STAND = 0,
	ROAR = 1,
	WALK = 2,
	THROW = 3,
	DIE = 4,
};
constexpr int State_size = 5;
constexpr const char * State_names[] = { "STAND", "ROAR", "WALK", "THROW", "DIE" };

template <typename Host> struct Golem : Host {
	using real = typename Host::real;
	using vec = typename Host::vec;
	using node = typename Host::node;
	using Host::Host;

	static constexpr real HURT_WAIT = Host::lit(0.5); // no blow lands for this long after one
	static constexpr real TOUCH_DAMAGE = Host::lit(1.0); // by whoever is attacking() and touches it
	static constexpr real GONE_AFTER = Host::lit(5.0); // a body lies this long
	static constexpr real TURN_SPEED = Host::lit(5.0);
	static constexpr vec EYES = vec::make(Host::lit(0.0), Host::lit(0.5), Host::lit(0.0)); // over its feet, to see and be seen by
	static constexpr real HEALTH = Host::lit(40.0);
	static constexpr real HEIGHT = Host::lit(4.0); // much taller than anyone else
	static constexpr real RADIUS = Host::lit(0.4);
	static constexpr real WALK_SPEED = Host::lit(1.75); // 14 of the original's units a second * 0.125
	static constexpr real ATTACK_RANGE = Host::lit(10.0); // throws from this near
	static constexpr real SPOT_RANGE = Host::lit(10.0); // roars when the target comes this near
	static constexpr real THROW_AT = Host::lit(0.7); // the rock leaves its hand this far into the throw
	static constexpr real THROW_COOLDOWN = Host::lit(2.0); // and the next no sooner than this
	static constexpr real ROCK_SPEED = Host::lit(25.0); // 200 of the original's units a second * 0.125
	static constexpr real ROCK_LIFE = Host::lit(5.0); // and it is gone, if it meets nothing
	static constexpr real HAND_UP = Host::lit(2.5); // its hand as it throws: this far over its feet,
	static constexpr real HAND_AHEAD = -Host::lit(1.0); // this far ahead of them
	static constexpr real HAND_ASIDE = -Host::lit(0.5); // and this far along its +X

	real health = Host::lit(1.0);
	bool is_dead = false;
	real hurt_wait = Host::lit(0.0);
	real dead_for = Host::lit(0.0);
	node target = node {};
	State doing = State::STAND;
	bool has_spotted_target = false;
	real throw_cooldown = Host::lit(0.0);
	bool anim_started = false;
	real throw_time = Host::lit(0.0);
	bool rock_thrown = false;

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
		int32_t met = this->touched();
		for (int32_t i = 0, i_end = met; i < i_end; ++i) {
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

	void die_in_Creature() {
		is_dead = true;
		this->velocity = vec::make(Host::lit(0.0), Host::lit(0.0), Host::lit(0.0));
		this->solid = false;
		this->animate_once(Anim::FALLING);
		this->died();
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

	// --- scripts/golem.gd's

	int32_t kind() {
		return Kind::GOLEM;
	}

	void start() {
		health = HEALTH;
	}

	void think(real dt) {
		if (throw_cooldown > Host::lit(0.0)) {
			throw_cooldown -= dt;
		}
		if (!this->here(target)) {
			target = this->player();
		}
		switch (doing) {
		case State::STAND: {
			standing();
			break;
		}
		case State::ROAR: {
			roaring(dt);
			break;
		}
		case State::WALK: {
			walking(dt);
			break;
		}
		case State::THROW: {
			throwing(dt);
			break;
		}
		default:
			break;
		}
	}

	// Its roar is under way: the story waits for it to finish.
	bool is_roaring() {
		return doing == State::ROAR;
	}

	// A blow can land: it has roared, and is no longer roaring.
	bool can_be_hurt() {
		return has_spotted_target && doing != State::ROAR;
	}

	bool take_damage(real amount, node attacker) {
		if (!can_be_hurt()) {
			return false;
		}
		return take_damage_in_Creature(amount, attacker);
	}

	// Its throw hurts whoever it touches.
	bool attacking() {
		return doing == State::THROW;
	}

	// It lies where it fell.
	void die() {
		die_in_Creature();
		change_state(State::DIE);
	}

	void lie([[maybe_unused]] real _dt) {
	}

	void change_state(State next) {
		doing = next;
		anim_started = false;
		throw_time = Host::lit(0.0);
		rock_thrown = false;
	}

	// Still, till its target comes near: then it roars.
	void standing() {
		stop();
		this->animate(Anim::STANDING);
		if (target != node {} && !has_spotted_target && distance_to(target) < SPOT_RANGE) {
			has_spotted_target = true;
			change_state(State::ROAR);
			this->roar();
		}
	}

	void roaring(real dt) {
		stop();
		if (target != node {}) {
			face(target, dt);
		}
		if (!anim_started) {
			anim_started = true;
			this->animate_once(Anim::ROARING);
		}
		if (this->animation_over()) {
			change_state(State::WALK);
		}
	}

	// At the target till close enough to throw; there, it waits for the next throw.
	void walking(real dt) {
		if (target == node {}) {
			change_state(State::STAND);
			return;
		}
		if (distance_to(target) < ATTACK_RANGE) {
			if (throw_cooldown <= Host::lit(0.0)) {
				change_state(State::THROW);
				return;
			}
			stop();
			face(target, dt);
			this->animate(Anim::STANDING);
			return;
		}
		face(target, dt);
		go(way_to(target).normalized() * WALK_SPEED);
		this->animate(Anim::WALKING);
	}

	void throwing(real dt) {
		stop();
		if (target != node {}) {
			face(target, dt);
		}
		if (!anim_started) {
			anim_started = true;
			this->animate_once(Anim::THROWING);
		}
		throw_time += dt;
		if (!rock_thrown && throw_time >= THROW_AT) {
			rock_thrown = true;
			throw_rock();
			throw_cooldown = THROW_COOLDOWN;
		}
		if (this->animation_over()) {
			change_state(State::WALK);
		}
	}

	// From its hand, but aimed from its middle, or every throw would miss to the one side.
	void throw_rock() {
		if (target == node {}) {
			return;
		}
		vec ahead = this->facing();
		vec hand = this->global_position + vec::make(Host::lit(0.0), Host::lit(1.0), Host::lit(0.0)) * HAND_UP + ahead * HAND_AHEAD + vec::make(ahead.get_z(), Host::lit(0.0), -ahead.get_x()) * HAND_ASIDE;
		vec aim = this->place_of(target) + EYES - (this->global_position + vec::make(Host::lit(0.0), Host::lit(1.0), Host::lit(0.0)) * HAND_UP);
		this->launch_rock(hand, aim.normalized() * ROCK_SPEED);
	}
};

} // namespace golem
