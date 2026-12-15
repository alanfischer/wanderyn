// The player as a body in a hop::lite world, and pmove's world (pmove.h): every trace the move
// makes goes through the lite world, so the player meets the world's bodies (creatures, crates)
// as well as the level (lite_world.h). And the player is a body in the world, so the bodies meet
// the player. pmove itself knows neither the BSP nor the ground: only this.
//
// The player's body is static: lite never moves it, pmove does. After each tick, place() puts the
// body where pmove left the player, with its velocity, so a bounce off the player sees how fast it
// was moving. The bodies can't push the player, as monsters can't in GoldSrc, and the player
// pushes them only by standing in their way.
//
// Units. pmove works in map units, the world in metres (lite_world.h): each trace converts its
// start and move to metres, to the nearest 1/65536 m (1/1638 unit), and its end back.
//
// What pmove gets from a trace (the player's box, hull 1) or a probe (a point, hull 0):
//   - against the level: what the level's own traceable gives, the hull and the ground under it;
//   - against a body: the exact first contact, backed off by DIST_EPSILON as a hull trace backs
//     off a plane, so the next trace starts clear of it;
//   - started touching something and moving away from it, or along it: not blocked by it (lite's
//     rule). A trace that starts sunk into the level reports the way out as its normal.
// What is water is the level's alone (lite_world::level::liquid_at).
//
// Integer arithmetic throughout, so the GBA and the PC agree bit for bit.
#pragma once
#include <stdint.h>

#include <hop/lite.h>

#include "lite_world.h"
#include "pmove.h"

namespace lite_player {

using F = hop::fixed16;
using V = hop::vec3<F>;

// Hull 1's box, 32 x 32 x 72 units, in metres: 0.4 x 0.4 x 0.9 half extents.
inline hop::lite::collider<F> collider() {
	return hop::lite::collider<F>::box(V(F::from_raw(26214), F::from_raw(26214), F::from_raw(58982)));
}

// The player's body, where the player is. Static: pmove moves it.
template <typename World> uint8_t add(World & w, const pmove::player & p) {
	return w.add_body(collider(), lite_world::to_metres(p.origin), F {}, hop::lite::body_static);
}

// After a tick: the body where pmove left the player, moving as it moves.
template <typename World> void place(World & w, uint8_t self, const pmove::player & p) {
	w.set_position(self, lite_world::to_metres(p.origin));
	w.set_velocity(self, lite_world::to_metres(p.velocity));
}

// pmove's world over a hop::lite world, whose traceable is `level`.
template <typename World> struct world {
	World * lite = nullptr;
	const lite_world::level * level = nullptr; // the lite world's traceable, for what is water
	uint8_t self = World::none; // the player's body, left out of its own traces
	int traces = 0;
	int body_hits = 0; // traces stopped by a body
	int sunk = 0; // traces that started sunk into the level

	pmove::trace_result trace(const F a[3], const F b[3]) {
		const F d[3] = { b[0] - a[0], b[1] - a[1], b[2] - a[2] };
		hop::lite::trace_hit<F> hit;
		return result(lite->trace_solid(hit, collider(), segment(a, d), self), hit, a, b, d);
	}
	pmove::trace_result probe(const F a[3], const F b[3]) {
		const F d[3] = { b[0] - a[0], b[1] - a[1], b[2] - a[2] };
		hop::lite::trace_hit<F> hit;
		return result(lite->trace_segment(hit, segment(a, d), self), hit, a, b, d);
	}
	bool liquid_at(const F p[3]) const { return level->liquid_at(p); }

private:
	static hop::segment<F> segment(const F a[3], const F d[3]) {
		hop::segment<F> seg;
		seg.origin = lite_world::to_metres(a);
		seg.direction = lite_world::to_metres(d);
		return seg;
	}

	// What lite met (`what`, and the hit), as pmove's trace from a to b (d = b - a).
	pmove::trace_result result(
	    uint8_t what, const hop::lite::trace_hit<F> & hit, const F a[3], const F b[3], const F d[3]) {
		++traces;
		pmove::trace_result tr;
		if (what == World::none) {
			pmove::detail::copy(tr.endpos, b);
			return tr;
		}
		const F n[3] = { hit.normal.x, hit.normal.y, hit.normal.z };
		F t = hit.time;
		if (what == World::traceable_hit) {
			sunk += t == F {} && hit.depth > F {};
		} else {
			++body_hits;
			// Back off to DIST_EPSILON clear of it, along the normal: GoldSrc's rule for a plane.
			const F eps = pmove::lit(hopbsp::DIST_EPSILON);
			const F closing = -pmove::detail::dot(d, n);
			if (closing > F {})
				t = t * closing > eps ? t - eps / closing : F {};
		}
		tr.hit = true;
		tr.fraction = t;
		for (int i = 0; i < 3; ++i) {
			tr.endpos[i] = a[i] + d[i] * t;
			tr.normal[i] = n[i];
		}
		return tr;
	}
};

} // namespace lite_player
