// The pickups' and weapons' brains for the native builds: the C++ that native/tools/gdsub.py makes
// of scripts/brains/pickup_brain.gd and weapon_brain.gd (pickup_gen.h, weapon_gen.h), and their
// hosts here, the twins of pickup_brain_host.gd and weapon_brain_host.gd. Each host function hands
// on to the body by the same name, as the Godot hosts hand on to scripts/item.gd and weapon.gd;
// the bodies are the game's (cast.h's on the calculator).
//
// The brains' floats are thousandths here: seconds as milliseconds. Plain C++17, no heap.
#pragma once
#include <stdint.h>

#include "pickup_gen.h"
#include "weapon_gen.h"

namespace pickup {

template <typename Body> class host {
public:
	using real = int32_t;
	static constexpr real lit(double v) { return static_cast<real>(v * 1000 + (v < 0 ? -0.5 : 0.5)); }

	Body * body = nullptr;

protected:
	bool toucher_alive() const { return body->toucher_alive(); }
	bool give() { return body->give(); }
	real respawn_time() const { return body->respawn_time(); }
	void disappear() { body->disappear(); }
	void reappear() { body->reappear(); }
};

// A pickup's brain on its body.
template <typename Body> using brain = PickupBrain<host<Body>>;

} // namespace pickup

namespace weapon {

template <typename Body> class host {
public:
	using real = int32_t;
	static constexpr real lit(double v) { return static_cast<real>(v * 1000 + (v < 0 ? -0.5 : 0.5)); }

	Body * body = nullptr;

protected:
	void swing() { body->swing(); }
	void strike() { body->strike(); }
};

// A weapon's brain on its body.
template <typename Body> using brain = WeaponBrain<host<Body>>;

} // namespace weapon
