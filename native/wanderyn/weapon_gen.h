// Made by lite-godot's tools/gdsub.py from scripts/brains/weapon_brain.gd, whose host is scripts/brains/weapon_brain_host.gd: edit
// those, not this. gdsub.py --check says whether it is up to date.
//
// What a held weapon does when its holder uses it: a blow (or a shot) at a time, the next only
// once the last has finished. One copy for every build, as pickup_brain.gd: Godot runs this
// (scripts/weapon.gd), and the calculator its C++ (native/wanderyn/weapon_gen.h).
//
// Its host (weapon_brain_host.gd) is the weapon's body: its swing (an
// animation, a sound), what its blow does (whoever is within its reach hurt, or a bolt fired),
// and telling the brain when the swing is over.
#pragma once
#include <stdint.h>

namespace weapon {

template <typename Host> struct WeaponBrain : Host {
	using real = typename Host::real;
	using Host::Host;

	bool busy = false; // swinging

	// The holder uses it: a swing and its blow, unless one is under way.
	void use() {
		if (busy) {
			return;
		}
		busy = true;
		this->swing();
		this->strike();
	}

	// The swing is over: the next use swings again.
	void finished() {
		busy = false;
	}
};

// The host, as scripts/brains/weapon_brain_host.gd: each function hands on to the body
// by the same name. The script's floats are thousandths here: metres as millimetres,
// seconds as milliseconds.
template <typename Body> struct host {
	using real = int32_t;
	static constexpr real lit(double v) { return static_cast<real>(v * 1000 + (v < 0 ? -0.5 : 0.5)); }

	Body * body = nullptr;

protected:
	void swing() { body->swing(); }
	void strike() { body->strike(); }
};

// The script on a body: WeaponBrain<host<Body>>.
template <typename Body> using brain = WeaponBrain<host<Body>>;

} // namespace weapon
