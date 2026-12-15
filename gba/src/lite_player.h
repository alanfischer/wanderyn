// The player as a body in a hop::lite world. pmove (pmove.h) still moves the player, but its
// traces go through the world's trace_solid, so they meet the world's bodies (creatures, crates)
// as well as the level (lite_world.h). And the player is a body in the world, so the bodies meet
// the player.
//
// The player's body is static: lite never moves it, pmove does. After each tick, place() puts the
// body where pmove left the player, with its velocity, so a bounce off the player sees how fast it
// was moving. The bodies can't push the player, as monsters can't in GoldSrc, and the player
// pushes them only by standing in their way.
//
// Units. pmove works in map units, the world in metres (lite_world.h): each trace converts its
// start and move to metres, to the nearest 1/65536 m (1/1638 unit), and its end back.
//
// What pmove gets from a trace:
//   - against the level: what the level's own traceable gives, hull 1 for the player's box and
//     the ground under its feet, as pmove's own world traces them;
//   - against a body: the exact first contact, backed off by DIST_EPSILON as a hull trace backs
//     off a plane, so the next trace starts clear of it;
//   - started touching something and moving away from it, or along it: not blocked by it (lite's
//     rule). pmove's own trace has GoldSrc's allsolid, which stops the player dead; this one never
//     sets it, and a trace that starts sunk into the level reports the way out as its normal.
// Probes (the water jump's look for a bank) and what is water are the level's alone, as GoldSrc's
// are.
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

// pmove's world (see pmove::world) over a hop::lite world.
template <typename World> struct world {
	World * lite = nullptr;
	uint8_t self = World::none; // the player's body, left out of its own traces
	pmove::world level; // the level's hulls and ground, for probes and water
	int traces = 0;
	int body_hits = 0; // traces stopped by a body
	int sunk = 0; // traces that started sunk into the level

	hopbsp::hull_trace<F> trace(const F a[3], const F b[3]) {
		using M = hopbsp::hull_math<F>;
		++traces;
		const F d[3] = { b[0] - a[0], b[1] - a[1], b[2] - a[2] };
		hop::segment<F> seg;
		seg.origin = lite_world::to_metres(a);
		seg.direction = lite_world::to_metres(d);
		hop::lite::trace_hit<F> hit;
		const uint8_t what = lite->trace_solid(hit, collider(), seg, self);
		hopbsp::hull_trace<F> tr;
		tr.allsolid = false;
		if (what == World::none) {
			pmove::detail::copy(tr.endpos, b);
			tr.normal[0] = tr.normal[1] = tr.normal[2] = F {};
			return tr;
		}
		const F n[3] = { hit.normal.x, hit.normal.y, hit.normal.z };
		F t = hit.time;
		if (what == World::traceable_hit) {
			sunk += t == F {} && hit.depth > F {};
		} else {
			++body_hits;
			// Back off to DIST_EPSILON clear of it, along the normal: GoldSrc's rule for a plane.
			const F eps = M::lit(hopbsp::DIST_EPSILON);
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
	hopbsp::hull_trace<F> probe(const F a[3], const F b[3]) {
		++traces;
		return level.probe(a, b);
	}
	bool liquid_at(const F p[3]) const { return level.liquid_at(p); }
};

} // namespace lite_player
