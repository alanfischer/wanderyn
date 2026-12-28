// Made by lite-godot's tools/gdsub.py from scripts/brains/health_brain.gd, whose host is scripts/brains/health_brain_host.gd: edit
// those, not this. gdsub.py --check says whether it is up to date.
//
// A creature's health: a blow takes some, none can land again for half a second, and none at all
// once it is dead. One copy for every build, as pickup_brain.gd: Godot runs this
// (scripts/creature.gd), and the calculator its C++ (native/wanderyn/health_gen.h).
//
// Its host (health_brain_host.gd) is the creature's body: what it does
// when hurt (turns on whoever hurt it) and when it dies. Times are seconds.
#pragma once
#include <stdint.h>

namespace health {

template <typename Host> struct HealthBrain : Host {
	using real = typename Host::real;
	using Host::Host;

	static constexpr real COOLDOWN = Host::lit(0.5); // no blow lands for this long after one

	real health = Host::lit(1.0);
	bool dead = false;
	real cooldown = Host::lit(0.0);

	void think(real dt) {
		if (cooldown > Host::lit(0.0)) {
			cooldown -= dt;
		}
	}

	// A blow of amount: true if it landed.
	bool hurt(real amount) {
		if (dead || cooldown > Host::lit(0.0)) {
			return false;
		}
		health -= amount;
		cooldown = COOLDOWN;
		if (health <= Host::lit(0.0)) {
			dead = true;
			this->die();
		} else {
			this->hit();
		}
		return true;
	}
};

// The host, as scripts/brains/health_brain_host.gd: each function hands on to the body
// by the same name. The script's floats are thousandths here: metres as millimetres,
// seconds as milliseconds.
template <typename Body> struct host {
	using real = int32_t;
	static constexpr real lit(double v) { return static_cast<real>(v * 1000 + (v < 0 ? -0.5 : 0.5)); }

	Body * body = nullptr;

protected:
	void hit() { body->hit(); }
	void die() { body->die(); }
};

// The script on a body: HealthBrain<host<Body>>.
template <typename Body> using brain = HealthBrain<host<Body>>;

} // namespace health
