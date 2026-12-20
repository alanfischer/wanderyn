// A creature's health for the native builds: the C++ that native/tools/gdsub.py makes of
// scripts/brains/health_brain.gd (health_gen.h), and its host here, the twin of
// health_brain_host.gd, which hands each deed on to the creature's body by the same name, as
// the Godot host hands on to scripts/creature.gd; the body is the game's (cast.h's on the
// calculator). Health and seconds are thousandths here. Plain C++17, no heap.
#pragma once
#include <stdint.h>

#include "health_gen.h"

namespace health {

template <typename Body> class host {
public:
	using real = int32_t;
	static constexpr real lit(double v) { return static_cast<real>(v * 1000 + (v < 0 ? -0.5 : 0.5)); }

	Body * body = nullptr;

protected:
	void hit() { body->hit(); }
	void die() { body->die(); }
};

// A creature's health on its body.
template <typename Body> using brain = HealthBrain<host<Body>>;

} // namespace health
