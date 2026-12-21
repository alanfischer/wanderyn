// pmove's world (pmove.h) over either of hop's simulators, written once: hop::lite::world (made with
// HasTraceable) or the full hop::simulator. The two take the same calls (hop's README, "Swapping
// hop::lite and hop::simulator"): the level given by set_traceable, the player a body made by
// add_body, moved by its solid's set_position and set_velocity, and traced by trace_solid and
// trace_segment, which say what they met as a solid, the level's being traceable_solid(). So
// which simulator walks is only the type walk_player.h gives this.
//
// It answers as pmove-godot's pmove_lite.h and pmove_hop.h do, which it stands in for: the same
// units (map units for pmove, metres for the simulator), the player the static box of hull 1 that
// pmove moves and place() puts where pmove left it, and every trace's result made by pmove_lite's
// result(), a body's hit backed off by DIST_EPSILON. pmove_lite.h is included for those.
//
// Level is a hop::lite::traceable<F> (hop's simple_traceable) that answers
//
//   bool liquid_at(const hop::fixed16 u[3]) const    // u in map units
#pragma once
#include <stdint.h>

#include <pmove_lite.h>

namespace walk_world {

using F = pmove_lite::F;
using V = pmove_lite::V;

template <typename World, typename Level, int32_t UnitsPerMetre = 40> struct world : pmove_lite::counters {
	using simulator = World;
	World * sim = nullptr;
	const Level * level = nullptr;
	typename World::solid_ptr self; // the player's body, left out of its own traces

	// Over sim, the level its traceable.
	void attach(World * s, Level * l) {
		sim = s;
		level = l;
		sim->set_traceable(l);
	}

	// The player's body, where p is: hull 1's box, 32 x 32 x 72 units, static, as pmove moves it.
	void add(const pmove::player & p) {
		self = sim->add_body(hop::rounded_box<F>::box(pmove_lite::hull_half<UnitsPerMetre>()),
		    pmove_lite::to_metres<UnitsPerMetre>(p.origin), F {}, hop::body_static);
	}

	// After a tick: the body where pmove left the player, moving as it moves.
	void place(const pmove::player & p) {
		self->set_position(pmove_lite::to_metres<UnitsPerMetre>(p.origin));
		self->set_velocity(pmove_lite::to_metres<UnitsPerMetre>(p.velocity));
	}

	pmove::trace_result trace(const F a[3], const F b[3]) {
		const F d[3] = { b[0] - a[0], b[1] - a[1], b[2] - a[2] };
		hop::simple_trace_hit<F> hit;
		return finish(sim->trace_solid(hit, self, segment(a, d)), hit, a, b, d);
	}
	pmove::trace_result probe(const F a[3], const F b[3]) {
		const F d[3] = { b[0] - a[0], b[1] - a[1], b[2] - a[2] };
		hop::simple_trace_hit<F> hit;
		return finish(sim->trace_segment(hit, segment(a, d), self), hit, a, b, d);
	}
	bool liquid_at(const F p[3]) const { return level->liquid_at(p); }

private:
	static hop::segment<F> segment(const F a[3], const F d[3]) {
		hop::segment<F> seg;
		seg.origin = pmove_lite::to_metres<UnitsPerMetre>(a);
		seg.direction = pmove_lite::to_metres<UnitsPerMetre>(d);
		return seg;
	}

	pmove::trace_result finish(const typename World::solid_ptr & what, const hop::simple_trace_hit<F> & hit, const F a[3],
	    const F b[3], const F d[3]) {
		using pmove_lite::met;
		const met m = !what ? met::nothing : what == sim->traceable_solid() ? met::level : met::body;
		return pmove_lite::result(*this, m, hit.time, hit.depth, hit.normal, a, b, d);
	}
};

} // namespace walk_world
