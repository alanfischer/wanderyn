// Made by lite-godot's tools/gdsub.py from scripts/brains/crossbow_brain.gd, whose host is scripts/brains/crossbow_brain_host.gd: edit
// those, not this. gdsub.py --check says whether it is up to date.
//
// What a crossbow's bolt does, one of these to a bolt: it flies straight from the bow, and bursts
// on the first thing it meets, hurting whoever it struck and whoever stands by. One copy for every
// build, as pickup_brain.gd: Godot runs this (scripts/bolt.gd), and the GBA and the calculator its
// C++ (native/wanderyn/crossbow_gen.h).
//
// Its host (crossbow_brain_host.gd) is the bolt's body: how it moves and what it meets, who is
// there to be hurt, and its burst. Metres and seconds.
#pragma once
#include <stdint.h>

namespace crossbow {

template <typename Host> struct CrossbowBrain : Host {
	using real = typename Host::real;
	using vec = typename Host::vec;
	using Host::Host;

	static constexpr real SPEED = Host::lit(25.0); // 200 of the original's units * 0.125
	static constexpr real DAMAGE = Host::lit(4.0);
	static constexpr real SPLASH = Host::lit(0.8); // the original's box, 32 of its units * 0.025
	static constexpr real MUZZLE = Host::lit(0.1); // it starts this far ahead, clear of the bow
	static constexpr real LIFE = Host::lit(5.0); // and flies no longer than this

	bool flying = false;
	real age = Host::lit(0.0);

	// Shot from a place, the way aim points (a unit vector).
	void fire(vec from, vec aim) {
		flying = true;
		age = Host::lit(0.0);
		this->launch(from + aim * MUZZLE, aim * SPEED);
	}

	void think(real dt) {
		if (!flying) {
			return;
		}
		age += dt;
		if (age >= LIFE) {
			flying = false;
			this->vanish();
		}
	}

	// It met something, there.
	void met(vec at) {
		if (!flying) {
			return;
		}
		flying = false;
		for (int32_t i = 0; i < this->targets(); ++i) {
			if (this->target_here(i) && (this->struck(i) || this->target_at(i).distance_to(at) <= SPLASH)) {
				this->hurt(i, DAMAGE);
			}
		}
		this->explode(at);
	}
};

// The host, as scripts/brains/crossbow_brain_host.gd: each function hands on to the body
// by the same name. The script's floats are thousandths here: metres as millimetres,
// seconds as milliseconds.
// Its Vector3s are Vec, whose real is this one.
template <typename Body, typename Vec> struct host {
	using real = int32_t;
	using vec = Vec;
	static constexpr real lit(double v) { return static_cast<real>(v * 1000 + (v < 0 ? -0.5 : 0.5)); }

	Body * body = nullptr;

protected:
	void launch(vec from, vec velocity) { body->launch(from, velocity); }
	int32_t targets() { return body->targets(); }
	bool target_here(int32_t i) { return body->target_here(i); }
	vec target_at(int32_t i) { return body->target_at(i); }
	bool struck(int32_t i) { return body->struck(i); }
	void hurt(int32_t i, real damage) { body->hurt(i, damage); }
	void vanish() { body->vanish(); }
	void explode(vec at) { body->explode(at); }
};

// The script on a body: CrossbowBrain<host<Body, Vec>>.
template <typename Body, typename Vec> using brain = CrossbowBrain<host<Body, Vec>>;

} // namespace crossbow
