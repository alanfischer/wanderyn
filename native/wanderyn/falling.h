// What physics moves of a map's props, as Godot moves its RigidBody3Ds (scripts/weapon_look.gd,
// scenes/entities/lifeboat.tscn): the lifeboat and the weapons fall, are thrown, and come to rest,
// on hop::lite against the level the player walks (lite_world.h).
//
// Each has a simulator of its own, of one body, rather than a place in the player's: Godot's items
// meet the world alone (their collision mask), and nobody meets them, where in one simulator
// all its bodies meet.
//
// hop::lite neither turns a body nor rubs it, so here:
//   - the body is a small box, as thick as a weapon, at the prop's middle: one as long as an oar,
//     never tilting, would hang by an end off a slope;
//   - friction is this file's: Coulomb's, at Godot's own 1, so that what lands on anything under 45
//     degrees stays there. At rest it is left alone until it is put somewhere again.
//
// Integer arithmetic throughout, so every build agrees bit for bit.
#pragma once
#include <stdint.h>
#include <string.h>

#include <new>
#include <type_traits>

#include <hop/lite.h>

#include "lite_world.h"
#include "space.h"

namespace falling {

using F = lite_world::F;
using vec = lite_world::vec;

constexpr int32_t half = space::metre / 20; // the box's half extents: oar.tscn's is 0.1 m thick

class body {
public:
	int32_t was[3] {}; // the prop's place at the tick before, to draw it between
	bool awake = false; // falling or sliding: not held, frozen or at rest

	// A new one, held or frozen till put(). up: its box's middle over the prop's origin (Q16 map
	// units); damp: Godot's linear_damp, the share of its speed it loses a second.
	void make(int32_t up, int damp) {
		static_assert(std::is_trivially_destructible_v<sim_t>);
		up_ = up;
		damp_ = damp;
		awake = false;
		sim_ = new (mem_) sim_t();
		auto c = sim_->get_config();
		c.gravity = gravity();
		sim_->set_config(c);
		const F h = lite_world::to_metres(F::from_raw(half));
		self_ = sim_->add_body(hop::rounded_box<F>::box(vec(h, h, h)), vec {}, F::from_int(1));
		sim_->set_restitution(self_, F {}); // Godot's bounce is 0
	}
	// At pos (the prop's origin), moving at vel (metres a second), falling from there.
	void put(const int32_t pos[3], const vec & vel) {
		const F at[3] = { F::from_raw(pos[0]), F::from_raw(pos[1] + up_), F::from_raw(pos[2]) };
		sim_->set_position(self_, lite_world::to_metres(at));
		sim_->set_velocity(self_, vel);
		memcpy(was, pos, sizeof was);
		awake = true;
	}
	void hold() { awake = false; }

	// A tick of dt_ms in level: pos (the prop's origin) moved.
	void step(uint32_t dt_ms, lite_world::level * level, int32_t pos[3]) {
		if (!awake)
			return;
		const F dt = F::from_raw(static_cast<int32_t>((int64_t(dt_ms) << 16) / 1000));
		sim_->set_traceable(level);
		const vec before = sim_->get_velocity(self_) * (F::from_int(1) - F::from_int(damp_) * dt);
		sim_->set_velocity(self_, before);
		sim_->update(dt);
		rub(before, dt, level);
		const vec at = sim_->get_position(self_);
		for (int i = 0; i < 3; i++)
			pos[i] = lite_world::to_units(at[i]).raw - (i == 1 ? up_ : 0);
	}
	// Whether its middle is in water.
	bool in_water(const lite_world::level & level) const {
		F u[3];
		lite_world::to_units(sim_->get_position(self_), u);
		return level.liquid_at(u);
	}

private:
	using sim_t = hop::lite::simulator<F, 1, 1, true>;
	static vec gravity() { return vec(F {}, F::from_milli(-9800), F {}); } // Godot's default
	static F into(const vec & a, const vec & n) { return a.x * n.x + a.y * n.y + a.z * n.z; }

	// Friction, after a tick begun at `before`: what it lies on takes as much of its speed along the
	// surface as it pushed it back with, and one it stops is at rest.
	void rub(const vec & before, F dt, lite_world::level * level) {
		hop::lite::trace_hit<F> on;
		hop::segment<F> down;
		down.origin = sim_->get_position(self_);
		down.direction = vec(F {}, -lite_world::to_metres(F::from_raw(1 << 14)), F {}); // a quarter unit
		level->trace_solid(on, sim_->get_shape(self_), down);
		if (!on.hit || on.normal.y <= F {})
			return;
		const vec n = on.normal, v = sim_->get_velocity(self_);
		const F off = into(v, n);
		const vec along = v - n * off;
		// The push so far, and what is still to come for the gravity the tick ended with.
		F push = into(v - before - gravity() * dt, n);
		if (off < F {})
			push = push - off;
		const int64_t x = along.x.raw, y = along.y.raw, z = along.z.raw;
		const F speed = F::from_raw(static_cast<int32_t>(space::isqrt(x * x + y * y + z * z)));
		if (speed <= push) {
			sim_->set_velocity(self_, vec {});
			awake = false;
		} else if (push > F {}) {
			sim_->set_velocity(self_, along * ((speed - push) / speed));
		}
	}

	// Built in place by make(): as a member it would need static initialisation, which neither the
	// cart nor the calculator has (walk_player.h).
	alignas(sim_t) uint8_t mem_[sizeof(sim_t)] {};
	sim_t * sim_ = nullptr;
	uint8_t self_ = 0;
	int32_t up_ = 0;
	int damp_ = 0;
};

} // namespace falling
