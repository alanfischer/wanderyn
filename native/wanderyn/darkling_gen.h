// Made by lite-godot's tools/gdsub.py from scripts/darkling/darkling_brain.gd, whose host is scripts/darkling/darkling_brain_host.gd: edit
// those, not this. gdsub.py --check says whether it is up to date.
//
// What a darkling does: wait unseen till someone comes near, fall from the sky as a meteor and
// roll at them, stand up, then chase, strike and leap. One copy for every build: Godot runs this
// file as it is (scripts/darkling.gd), and the calculator runs the C++ extern/lite-godot/tools/gdsub.py makes
// of it (native/wanderyn/darkling_gen.h), as with the story.
//
// It only decides. Its host (darkling_brain_host.gd, and the C++ gdsub writes from it) is the
// darkling's body: what it sees (its target, how far, the ground) and what it does (moves, plays
// its animations, hurts). Each think the game calls think() with the time since the last.
// Distances are metres, times seconds.
#pragma once
#include <stdint.h>

namespace darkling {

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
	DEAD = 8,
};
constexpr int State_size = 9;
constexpr const char * State_names[] = { "SPAWN", "WAIT", "ROLL", "ROLL_TO_STAND", "IDLE", "CHASE", "ATTACK", "JUMP", "DEAD" };

// The animations it loops (the rest its moves play once).
enum Anim : uint8_t {
	STANDING = 0,
	WALKING = 1,
};
constexpr int Anim_size = 2;
constexpr const char * Anim_names[] = { "STANDING", "WALKING" };

template <typename Host> struct DarklingBrain : Host {
	using real = typename Host::real;
	using Host::Host;

	static constexpr real ATTACK_RANGE = Host::lit(1.5); // strikes this near (60 of the original's units)
	static constexpr real JUMP_MIN = Host::lit(1.5); // leaps from this far
	static constexpr real JUMP_MAX = Host::lit(1.75); // to this far
	static constexpr real DETECTION = Host::lit(5.5); // notices from this far, and gives up past it unseen
	static constexpr real NEAR = Host::lit(2.0); // wakes this near, seen or not
	static constexpr real STRIKE_REACH = Host::lit(2.25); // a blow lands this near, its range and a half
	static constexpr real STRIKE_AT = Host::lit(0.5); // a strike lands this far into its animation
	static constexpr real ROLL_TIMEOUT = Host::lit(3.0); // a roll ends by this long
	static constexpr real LANDED = Host::lit(0.5); // a roll ends this near its spawn's height

	State state = State::SPAWN;
	bool act_normal = false; // hunting: after landing, or once roused
	real roll_time = Host::lit(0.0);
	bool has_landed = false; // never rolls again
	bool jump_started = false;
	bool was_in_air = false;
	bool attack_started = false;
	bool attack_hit = false;

	// From the sky (it waits hidden), or standing where it is.
	void start(bool from_sky) {
		if (from_sky) {
			state = State::SPAWN;
		} else {
			state = State::IDLE;
			act_normal = true;
		}
	}

	void think(real dt) {
		this->drop_dead_target();
		if (act_normal && !this->has_target()) {
			this->target_player();
		}
		switch (state) {
		case State::SPAWN: {
			state = State::WAIT;
			break;
		}
		case State::WAIT: {
			wait();
			break;
		}
		case State::ROLL: {
			roll(dt);
			break;
		}
		case State::ROLL_TO_STAND: {
			roll_to_stand();
			break;
		}
		case State::IDLE: {
			idle(dt);
			break;
		}
		case State::CHASE: {
			chase(dt);
			break;
		}
		case State::ATTACK: {
			attack();
			break;
		}
		case State::JUMP: {
			jump();
			break;
		}
		default:
			break;
		}
	}

	// Its roll, strike and leap hurt whoever they touch.
	bool attacking() {
		return state == State::ROLL || state == State::ATTACK || state == State::JUMP;
	}

	// Hidden, till its target (the one it was given, or the nearest) comes near.
	void wait() {
		this->hide_away();
		this->choose_target();
		if (this->has_target() && this->target_distance_from_spawn() < DETECTION) {
			start_roll();
		}
	}

	void start_roll() {
		if (has_landed) {
			state = State::CHASE;
			return;
		}
		this->fall_from_sky();
		roll_time = Host::lit(0.0);
		state = State::ROLL;
	}

	void roll(real dt) {
		roll_time += dt;
		if (!this->has_target()) {
			end_roll();
			return;
		}
		this->roll_toward_target();
		if (this->rolled_into_something() || this->height_above_spawn() <= LANDED || roll_time > ROLL_TIMEOUT) {
			end_roll();
		}
	}

	void end_roll() {
		this->land();
		roll_time = Host::lit(0.0);
		state = State::ROLL_TO_STAND;
	}

	void roll_to_stand() {
		if (this->animation_over()) {
			has_landed = true;
			act_normal = true;
			state = State::CHASE;
			return;
		}
		this->stand_up();
	}

	void idle(real dt) {
		this->stop();
		this->animate(Anim::STANDING);
		if (!this->has_target()) {
			return;
		}
		real dist = this->distance_to_target();
		this->face_target(dt);
		if (dist < NEAR || this->sees_target() || act_normal) {
			act_normal = true;
			state = State::CHASE;
		}
	}

	void chase(real dt) {
		if (!this->has_target()) {
			state = State::IDLE;
			return;
		}
		real dist = this->distance_to_target();
		this->face_target(dt);
		if (dist > DETECTION && !this->sees_target()) {
			act_normal = false;
			state = State::IDLE;
			return;
		}
		if (dist < ATTACK_RANGE) {
			state = State::ATTACK;
			return;
		}
		if (dist >= JUMP_MIN && dist < JUMP_MAX) {
			state = State::JUMP;
			return;
		}
		this->walk_toward_target();
		this->animate(Anim::WALKING);
	}

	void attack() {
		this->stop();
		if (!attack_started) {
			attack_started = true;
			attack_hit = false;
			this->strike();
			return;
		}
		if (!attack_hit && this->animation_time() > STRIKE_AT) {
			attack_hit = true;
			this->hurt_target(STRIKE_REACH);
		}
		if (this->animation_over()) {
			attack_started = false;
			state = State::CHASE;
		}
	}

	void jump() {
		if (!jump_started) {
			jump_started = true;
			was_in_air = false;
			attack_hit = false;
			this->leap();
			return;
		}
		if (!this->on_ground()) {
			was_in_air = true;
		}
		if (was_in_air && this->on_ground()) {
			if (!attack_hit) {
				attack_hit = true;
				this->hurt_target(STRIKE_REACH);
			}
			jump_started = false;
			was_in_air = false;
			state = State::CHASE;
		}
	}
};

// The host, as scripts/darkling/darkling_brain_host.gd: each function hands on to the body
// by the same name. The script's floats are thousandths here: metres as millimetres,
// seconds as milliseconds.
template <typename Body> struct host {
	using real = int32_t;
	static constexpr real lit(double v) { return static_cast<real>(v * 1000 + (v < 0 ? -0.5 : 0.5)); }

	Body * body = nullptr;

protected:
	bool has_target() { return body->has_target(); }
	real distance_to_target() { return body->distance_to_target(); }
	real target_distance_from_spawn() { return body->target_distance_from_spawn(); }
	bool sees_target() { return body->sees_target(); }
	bool on_ground() { return body->on_ground(); }
	bool rolled_into_something() { return body->rolled_into_something(); }
	real height_above_spawn() { return body->height_above_spawn(); }
	bool animation_over() { return body->animation_over(); }
	real animation_time() { return body->animation_time(); }
	void drop_dead_target() { body->drop_dead_target(); }
	void target_player() { body->target_player(); }
	void choose_target() { body->choose_target(); }
	void hide_away() { body->hide_away(); }
	void fall_from_sky() { body->fall_from_sky(); }
	void roll_toward_target() { body->roll_toward_target(); }
	void land() { body->land(); }
	void stand_up() { body->stand_up(); }
	void stop() { body->stop(); }
	void face_target(real dt) { body->face_target(dt); }
	void walk_toward_target() { body->walk_toward_target(); }
	void animate(int32_t anim) { body->animate(anim); }
	void strike() { body->strike(); }
	void leap() { body->leap(); }
	void hurt_target(real reach) { body->hurt_target(reach); }
};

// The script on a body: DarklingBrain<host<Body>>.
template <typename Body> using brain = DarklingBrain<host<Body>>;

} // namespace darkling
