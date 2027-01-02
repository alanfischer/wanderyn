// Made by lite-godot's tools/gdsub.py from scripts/soldier.gd, on scripts/creature.gd, whose host is addons/lite/actor.gd: edit
// those, not this. gdsub.py --check says whether it is up to date.
//
// A soldier, who follows the story: walks or runs to the point he is sent to, talks while his line lasts, and
// goes for whoever hurts him. One copy for every build, as creature.gd: Godot runs this file as it is, and
// the GBA and the calculator its C++ (native/wanderyn/soldier_gen.h). How he looks and sounds in Godot is
// soldier_look.gd's.
#pragma once
#include <stdint.h>

namespace soldier {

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

// What he is doing.
enum State : uint8_t {
	IDLE = 0,
	WALK = 1,
	RUN = 2,
	TALK = 3,
	COMBAT = 4,
};
constexpr int State_size = 5;
constexpr const char * State_names[] = { "IDLE", "WALK", "RUN", "TALK", "COMBAT" };

constexpr int32_t SWAY_EVERY = 96; // metres he goes for his heading to swing a slope of one
constexpr int32_t STRAIGHTEN = 8; // metres: nearer than this his bend closes, in step with how near he is

template <typename Host> struct Soldier : Host {
	using real = typename Host::real;
	using vec = typename Host::vec;
	using node = typename Host::node;
	using Host::Host;

	static constexpr real HURT_WAIT = Host::lit(0.5); // no blow lands for this long after one
	static constexpr real TOUCH_DAMAGE = Host::lit(1.0); // by whoever is attacking() and touches it
	static constexpr real GONE_AFTER = Host::lit(5.0); // a body lies this long
	static constexpr real TURN_SPEED = Host::lit(5.0);
	static constexpr vec EYES = vec::make(Host::lit(0.0), Host::lit(0.5), Host::lit(0.0)); // over its feet, to see and be seen by
	static constexpr real WALK_SPEED = Host::lit(0.5625); // the ground's friction keeps him to about 0.5
	static constexpr real RUN_SPEED = Host::lit(2.375);
	static constexpr real ARRIVAL = Host::lit(0.75); // stops this near where he is sent: Bob, at his last point, in reach of the darkling there
	static constexpr real RUN_FROM = Host::lit(2.0); // and runs from further off than this
	static constexpr real SWORD_REACH = Host::lit(2.0); // nearer than this he swings, further off he runs at them
	static constexpr real LEAN = Host::lit(0.15); // most he bears off it, as a slope across his way (about 8.5 degrees)
	static constexpr real SWAY = Host::lit(0.1); // how far his heading swings either side of his lean, as a slope
	static constexpr real SWING = Host::lit(19.2); // so a swing from one side to the other takes this many metres: 2 * SWAY * SWAY_EVERY
	static constexpr real SHARP_TURN = Host::lit(1.0); // his facing this far from his way (60 degrees, between the two unit vectors) slows him to a walk

	real health = Host::lit(1.0);
	bool is_dead = false;
	real hurt_wait = Host::lit(0.0);
	real dead_for = Host::lit(0.0);
	node target = node {};
	State doing = State::IDLE;
	vec way_point = vec::make(Host::lit(0.0), Host::lit(0.0), Host::lit(0.0)); // where he is sent, while he walks or runs
	bool is_hostile = false; // to his target, who hurt him
	bool swinging = false;
	real lean = Host::lit(0.0); // this trip's: how far he bears off to his right (less than 0, his left)
	real swayed = Host::lit(0.0); // metres into his heading's swing from one side to the other
	bool swaying_right = true;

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

	// Whoever touches it now is hurt.
	bool attacking() {
		return false;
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

	// --- scripts/soldier.gd's

	int32_t kind() {
		return Kind::SOLDIER;
	}

	void walk_to(vec place) {
		way_point = place;
		doing = State::WALK;
		lean = this->random(-LEAN, LEAN);
		swayed = this->random(Host::lit(0.0), SWING);
	}

	// Stands and talks, till he is no longer speaking.
	void talk() {
		doing = State::TALK;
	}

	void think(real dt) {
		if (!this->here(target)) {
			target = this->player();
			is_hostile = false;
		}
		switch (doing) {
		case State::IDLE: {
			stop();
			this->animate(Anim::STANDING);
			this->attend(dt);
			break;
		}
		case State::WALK: {
			walking(dt);
			break;
		}
		case State::RUN: {
			running(dt);
			break;
		}
		case State::TALK: {
			talking(dt);
			break;
		}
		case State::COMBAT: {
			fighting(dt);
			break;
		}
		default:
			break;
		}
	}

	void walking(real dt) {
		real away = this->flat(way_point - this->global_position).length();
		if (away < ARRIVAL) {
			doing = State::IDLE;
		} else if (away > RUN_FROM) {
			doing = State::RUN;
		} else {
			head_for(away, WALK_SPEED, dt);
			this->animate(Anim::WALKING);
		}
	}

	void running(real dt) {
		real away = this->flat(way_point - this->global_position).length();
		if (away < ARRIVAL) {
			doing = State::IDLE;
		} else if (away < RUN_FROM) {
			doing = State::WALK;
		} else {
			head_for(away, RUN_SPEED, dt);
			this->animate(Anim::RUNNING);
		}
	}

	// Toward his way point, away across the ground, at speed: along his bent way, and where he faces, so he turns as he goes
	// and a sharp turn slows him.
	void head_for(real away, real speed, real dt) {
		vec straight = this->flat(way_point - this->global_position).normalized();
		vec right = vec::make(-straight.get_z(), Host::lit(0.0), straight.get_x());
		vec bend = right * (lean + sway());
		if (away < Host::lit(1.0) * STRAIGHTEN) {
			bend = bend * (away / STRAIGHTEN);
		}
		vec way = (straight + bend).normalized();
		this->turn_toward(way, TURN_SPEED, dt);
		vec ahead = this->facing();
		if ((ahead - way).length() > SHARP_TURN) {
			speed = WALK_SPEED;
		}
		go(ahead * speed);
		keep_swaying(dt);
	}

	// His heading's swing now, as a slope to his right: from one side to the other and back, by how far he goes.
	real sway() {
		real across = swayed / SWAY_EVERY;
		return (swaying_right ? across - SWAY : SWAY - across);
	}

	void keep_swaying(real dt) {
		swayed += (this->flat(this->velocity) * dt).length();
		if (swayed > SWING) {
			swayed -= SWING;
			swaying_right = !swaying_right;
		}
	}

	void talking(real dt) {
		stop();
		if (!this->is_speaking()) {
			doing = State::IDLE;
			return;
		}
		this->animate(Anim::TALKING);
		this->attend(dt);
	}

	// Runs at them, and swings at them once there.
	void fighting(real dt) {
		if (target == node {} || !is_hostile) {
			doing = State::IDLE;
			return;
		}
		face(target, dt);
		if (distance_to(target) > SWORD_REACH) {
			swinging = false;
			go(way_to(target).normalized() * RUN_SPEED);
			this->animate(Anim::CHARGING);
			return;
		}
		stop();
		if (!swinging || this->animation_over()) {
			swinging = true;
			this->animate_once(Anim::STRIKING);
			this->swing();
		}
	}

	// Neither the player's blows nor another soldier's hurt him. Whoever else strikes him, he goes for.
	bool take_damage(real amount, node attacker) {
		if (this->kind_of(attacker) == Kind::PLAYER || this->kind_of(attacker) == Kind::SOLDIER) {
			return false;
		}
		bool landed = take_damage_in_Creature(amount, attacker);
		if (!is_dead && attacker != node {}) {
			target = attacker;
			is_hostile = true;
			swinging = false;
			doing = State::COMBAT;
		}
		return landed;
	}
};

} // namespace soldier
