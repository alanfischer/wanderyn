// Made by lite-godot's tools/gdsub.py from scripts/golem/golem_brain.gd, whose host is scripts/golem/golem_brain_host.gd: edit
// those, not this. gdsub.py --check says whether it is up to date.
//
// What the golem does: stands till the player comes near, roars, then walks at them and, once
// close enough, throws rocks, a throw every two seconds at most; and it can't be hurt till its
// roar is over. One copy for every build: Godot runs this file as it is (scripts/golem.gd), and
// the calculator runs the C++ extern/lite-godot/tools/gdsub.py makes of it (native/wanderyn/golem_gen.h), as with
// the darkling.
//
// It only decides. Its host (golem_brain_host.gd, and the C++ gdsub writes from it) is the
// golem's body: what it sees (its target, how far) and what it does (moves, plays its
// animations, throws). Each think the game calls think() with the time since the last.
// Distances are metres, times seconds.
#pragma once
#include <stdint.h>

namespace golem {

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

// Its animations: the first two loop, the others play once.
enum Anim : uint8_t {
	STANDING = 0,
	WALKING = 1,
	ROARING = 2,
	THROWING = 3,
};
constexpr int Anim_size = 4;
constexpr const char * Anim_names[] = { "STANDING", "WALKING", "ROARING", "THROWING" };

template <typename Host> struct GolemBrain : Host {
	using real = typename Host::real;
	using Host::Host;

	static constexpr real ATTACK_RANGE = Host::lit(10.0); // throws from this near
	static constexpr real SPOT_RANGE = Host::lit(10.0); // roars when the target comes this near
	static constexpr real THROW_AT = Host::lit(0.7); // the rock leaves its hand this far into the throw
	static constexpr real THROW_COOLDOWN = Host::lit(2.0); // and the next no sooner than this

	State state = State::STAND;
	bool has_spotted_target = false;
	real throw_cooldown = Host::lit(0.0);
	bool anim_started = false;
	real throw_time = Host::lit(0.0);
	bool rock_thrown = false;

	void think(real dt) {
		if (throw_cooldown > Host::lit(0.0)) {
			throw_cooldown -= dt;
		}
		if (!this->has_target()) {
			this->target_player();
		}
		switch (state) {
		case State::STAND: {
			stand();
			break;
		}
		case State::ROAR: {
			roaring(dt);
			break;
		}
		case State::WALK: {
			walk(dt);
			break;
		}
		case State::THROW: {
			throw_(dt);
			break;
		}
		default:
			break;
		}
	}

	// A blow can land: it has roared, and is no longer roaring.
	bool can_be_hurt() {
		return has_spotted_target && state != State::ROAR;
	}

	// Its throw hurts whoever it touches.
	bool attacking() {
		return state == State::THROW;
	}

	// Dead: it does nothing more.
	void fall() {
		change_state(State::DIE);
	}

	void change_state(State next) {
		state = next;
		anim_started = false;
		throw_time = Host::lit(0.0);
		rock_thrown = false;
	}

	// Still, till its target comes near: then it roars.
	void stand() {
		this->stop();
		this->animate(Anim::STANDING);
		if (this->has_target() && !has_spotted_target && this->distance_to_target() < SPOT_RANGE) {
			has_spotted_target = true;
			change_state(State::ROAR);
			this->roar();
		}
	}

	void roaring(real dt) {
		this->stop();
		this->face_target(dt);
		if (!anim_started) {
			anim_started = true;
			this->play_once(Anim::ROARING);
		}
		if (this->animation_over()) {
			change_state(State::WALK);
		}
	}

	// At the target till close enough to throw; there, it waits for the next throw.
	void walk(real dt) {
		if (!this->has_target()) {
			change_state(State::STAND);
			return;
		}
		if (this->distance_to_target() < ATTACK_RANGE) {
			if (throw_cooldown <= Host::lit(0.0)) {
				change_state(State::THROW);
				return;
			}
			this->stop();
			this->face_target(dt);
			this->animate(Anim::STANDING);
			return;
		}
		this->face_target(dt);
		this->walk_toward_target();
		this->animate(Anim::WALKING);
	}

	void throw_(real dt) {
		this->stop();
		this->face_target(dt);
		if (!anim_started) {
			anim_started = true;
			this->play_once(Anim::THROWING);
		}
		throw_time += dt;
		if (!rock_thrown && throw_time >= THROW_AT) {
			rock_thrown = true;
			this->throw_rock();
			throw_cooldown = THROW_COOLDOWN;
		}
		if (this->animation_over()) {
			change_state(State::WALK);
		}
	}
};

// The host, as scripts/golem/golem_brain_host.gd: each function hands on to the body
// by the same name. The script's floats are thousandths here: metres as millimetres,
// seconds as milliseconds.
template <typename Body> struct host {
	using real = int32_t;
	static constexpr real lit(double v) { return static_cast<real>(v * 1000 + (v < 0 ? -0.5 : 0.5)); }

	Body * body = nullptr;

protected:
	bool has_target() { return body->has_target(); }
	real distance_to_target() { return body->distance_to_target(); }
	bool animation_over() { return body->animation_over(); }
	void target_player() { body->target_player(); }
	void stop() { body->stop(); }
	void face_target(real dt) { body->face_target(dt); }
	void walk_toward_target() { body->walk_toward_target(); }
	void animate(int32_t anim) { body->animate(anim); }
	void play_once(int32_t anim) { body->play_once(anim); }
	void roar() { body->roar(); }
	void throw_rock() { body->throw_rock(); }
};

// The script on a body: GolemBrain<host<Body>>.
template <typename Body> using brain = GolemBrain<host<Body>>;

} // namespace golem
