// The level as hop::lite sees it: the BSP's hulls and, on the island, its ground, as one
// hop::lite::traceable. A lite world made with HasTraceable sweeps its bodies against this as
// well as against each other, so darklings, arrows and the player meet the walls, the terrain
// and one another through the same world.
//
// Units. The lite world runs in metres, z up, as the game does: fixed16 holds ±32768, and
// lite's rounded-edge solve squares a body's offset times its move, which in map units (40 to
// the metre) runs past that for a body moving 20 units a tick. The level is in map units, so
// this converts at its edge: metres to map units is a multiply by 40 of the raw value, exact;
// the one way back, a depth, is a divide, to the nearest 1/65536 m.
//
// Against the BSP a collider is its bounding box (the hulls are boxes swept through planes):
// rounding is lost there, as hop-godot loses it. The hull is GoldSrc's pick by size, as
// hop-godot's trace_solid picks it (hull_for_size): under 32 units wide, hull 0 expanded by the
// box as the walk descends it; else hull 1, 2 or 3, which the compiler expanded for its own box,
// the mover's low corner on the hull's. Against the ground (ground_trace.h) a collider is the
// point under its middle, its box's depth below its centre.
//
// Integer arithmetic throughout, so the GBA and the PC agree bit for bit.
#pragma once
#include <stdint.h>

#include <hop/lite.h>
#include <hop_bsp_hull.h>

#include "ground_trace.h"

namespace lite_world {

using F = hop::fixed16;
using vec = hop::vec3<F>;

inline constexpr int32_t units_per_metre = 40;

// Metres to map units: exact. In range to ±819 m, past any map.
inline F to_units(F m) { return F::from_raw(m.raw * units_per_metre); }
// Map units to metres, to the nearest raw.
inline F to_metres(F u) {
	const int32_t r = u.raw;
	return F::from_raw(r >= 0 ? (r + units_per_metre / 2) / units_per_metre : -((-r + units_per_metre / 2) / units_per_metre));
}
inline vec to_metres(const F u[3]) { return { to_metres(u[0]), to_metres(u[1]), to_metres(u[2]) }; }

// GoldSrc's hull for a box this many units across (x) and tall: hopbsp::hull_for_size, in
// integers, so the GBA needs no floats for it.
inline int hull_for_size(F sx, F sz) {
	if (sx < F::from_int(32))
		return 0;
	if (sx <= F::from_int(36))
		return sz <= F::from_int(36) ? 3 : 1;
	return 2;
}

class level : public hop::lite::traceable<F> {
public:
	// What a hit's user_id names.
	static constexpr uintptr_t hit_map = 1;
	static constexpr uintptr_t hit_ground = 2;

	// hulls: the map's four (hulls::load_hulls). ground: the island's, or null. mins, maxs: the
	// level's bound in map units, for the world's cull.
	level(const hopbsp::hull<F> * hulls, const map::ground * ground, const F mins[3], const F maxs[3])
	    : hulls_(hulls), ground_(ground) {
		bound_.mins = to_metres(mins);
		bound_.maxs = to_metres(maxs);
	}

	int traces = 0; // hull sweeps, for the bench

	void get_bound(hop::aa_box<F> & result) override { result = bound_; }

	void trace_segment(hop::lite::trace_hit<F> & result, const hop::segment<F> & seg) override {
		F a[3], b[3];
		ends(seg, a, b);
		const F none[3] = {};
		trace(result, hulls_[0], a, b, none, none, a, b, 0);
	}

	void trace_solid(hop::lite::trace_hit<F> & result, const hop::lite::collider<F> & c, const hop::segment<F> & seg) override {
		// The collider's box, half extents in map units.
		const F e[3] = { to_units(c.half.x + c.radius), to_units(c.half.y + c.radius), to_units(c.half.z + c.radius) };
		const int hi = hull_for_size(e[0] + e[0], e[2] + e[2]);
		F a[3], b[3];
		ends(seg, a, b);
		if (hi == 0) {
			trace(result, hulls_[0], a, b, e, e, a, b, e[2].raw);
			return;
		}
		// A sized hull: trace the point that puts the mover's low corner on the hull's.
		F ha[3], hb[3], extent[3];
		for (int i = 0; i < 3; ++i) {
			extent[i] = F::from_int(-hopbsp::HULL_SIZES[hi].mins[i]);
			const F off = extent[i] - e[i];
			ha[i] = a[i] + off;
			hb[i] = b[i] + off;
		}
		const F none[3] = {};
		trace(result, hulls_[hi], ha, hb, none, extent, a, b, e[2].raw);
	}

private:
	// A move into a surface it touches by less than this (map units) is along it.
	static constexpr F along_slop = F::from_raw(256); // 1/256 unit

	const hopbsp::hull<F> * hulls_;
	const map::ground * ground_;
	hop::aa_box<F> bound_;

	static void ends(const hop::segment<F> & seg, F a[3], F b[3]) {
		a[0] = to_units(seg.origin.x);
		a[1] = to_units(seg.origin.y);
		a[2] = to_units(seg.origin.z);
		b[0] = a[0] + to_units(seg.direction.x);
		b[1] = a[1] + to_units(seg.direction.y);
		b[2] = a[2] + to_units(seg.direction.z);
	}

	// The hull h from ha to hb, expanded by the box `half` as it is walked (hull 0; zeros for a
	// point or a sized hull), then the ground from ga to gb (the collider's centre) with the
	// box's depth `below` (Q16 units). extent: the box the hull behaves as, for a push-out.
	void trace(hop::lite::trace_hit<F> & result, const hopbsp::hull<F> & h, const F ha[3], const F hb[3], const F half[3],
	           const F extent[3], const F ga[3], const F gb[3], int32_t below) {
		++traces;
		result = hop::lite::trace_hit<F> {};
		const bool has_box = (half[0].raw | half[1].raw | half[2].raw) != 0;
		// A body touching a surface and moving along it, or off it, isn't blocked by it (the
		// traceable's rule), but the walk stops there, at time 0, and says nothing of what is
		// ahead: a creature sliding along a wall went through the floor beyond. So trace again
		// from just off the surface it touches (past how far the box is sunk in it, and twice
		// DIST_EPSILON): an ordinary trace from outside it, which finds what the move meets.
		// Twice, for a body on a floor and along a wall. The body stays where it is, sunk in
		// or not: a move into the surface pushes it out.
		const F d[3] = { hb[0] - ha[0], hb[1] - ha[1], hb[2] - ha[2] };
		F a[3] = { ha[0], ha[1], ha[2] }, b[3] = { hb[0], hb[1], hb[2] };
		hopbsp::hull_trace<F> tr;
		bool along = false;
		for (int nudge = 0;; ++nudge) {
			tr = has_box ? hopbsp::hull_sweep_box(h, a, b, hopbsp::BLOCK_SOLID, half, F {})
			             : hopbsp::hull_sweep(h, a, b, hopbsp::BLOCK_SOLID);
			along = !tr.allsolid && !tr.exited && tr.hit && tr.fraction == F {} &&
			        d[0] * tr.normal[0] + d[1] * tr.normal[1] + d[2] * tr.normal[2] >= -along_slop;
			if (!along || nudge == 2)
				break;
			const F off = (has_box ? box_depth(h, a, tr.normal, half) : F {}) + hopbsp::hull_math<F>::lit(hopbsp::DIST_EPSILON * 2);
			for (int i = 0; i < 3; ++i) {
				a[i] = a[i] + tr.normal[i] * off;
				b[i] = b[i] + tr.normal[i] * off;
			}
		}
		if (along && has_box) {
			// Still touching after both, and moving along: a box overlapping a corner its
			// centre is clear of, which box_depth can't measure. The centre's own trace, so it
			// stops at least at a floor ahead, where box_depth sees the box sunk in and the
			// push out lifts it.
			tr = hopbsp::hull_sweep(h, a, b, hopbsp::BLOCK_SOLID);
		}
		if (tr.allsolid || tr.exited) {
			// Started inside: which way out, and how far.
			inside(result, h, a, half, extent);
		} else if (tr.hit) {
			result.hit = true;
			result.time = tr.fraction;
			result.normal = { tr.normal[0], tr.normal[1], tr.normal[2] };
			result.user_id = hit_map;
			if (has_box && tr.fraction == F {})
				result.depth = to_metres(box_depth(h, a, tr.normal, half));
		}
		if (!ground_ || (result.hit && result.time == F {} && result.depth > F {}))
			return;
		// The ground: its sweep stops at the last point clear of it; one that starts under it
		// stops where it would sink further.
		const int32_t clear = ga[2].raw - below - ground_trace::height(*ground_, ga[0].raw, ga[1].raw);
		if (clear < 0) {
			int32_t dx, dy;
			ground_trace::height(*ground_, ga[0].raw, ga[1].raw, &dx, &dy);
			F n[3] = { F::from_raw(-dx), F::from_raw(-dy), F::from_int(1) };
			const F len = hopbsp::hull_math<F>::length(n);
			for (int i = 0; i < 3; ++i)
				n[i] = n[i] / len;
			result.hit = true;
			result.time = F {};
			result.normal = { n[0], n[1], n[2] };
			result.depth = to_metres(F::from_raw(-clear) * n[2]); // the rise, along the normal
			result.user_id = hit_ground;
			return;
		}
		const hopbsp::hull_trace<F> g = ground_trace::sweep(*ground_, ga, gb, below);
		// Both at once (a body in the crease of a rock and the ground): the one the move goes
		// into harder. lite takes that one's part of the velocity off and sweeps again, and
		// meets the other: in a few passes, along the crease. Always the map's, the ground's
		// part was never taken off, and the body hung there gathering gravity.
		auto into = [&](const F n[3]) { return d[0] * n[0] + d[1] * n[1] + d[2] * n[2]; };
		const F mn[3] = { result.normal.x, result.normal.y, result.normal.z };
		if (g.hit && (!result.hit || g.fraction < result.time || (g.fraction == result.time && into(g.normal) < into(mn)))) {
			result.hit = true;
			result.time = g.fraction;
			result.normal = { g.normal[0], g.normal[1], g.normal[2] };
			result.depth = F {};
			result.user_id = hit_ground;
		}
	}

	// How far a box touching a surface at the start of its sweep is into it. Hull 0's sweep
	// expands each plane by the box, which finds the touch but says nothing of its depth: a box
	// that starts half into a wall reads as one resting on it, and lite lets it slide along, and
	// further in. So, from the box's centre along -n, the distance to the surface, against how
	// far the box reaches along n. A box resting on a surface sits a hair clear of it: no depth.
	static F box_depth(const hopbsp::hull<F> & h, const F p[3], const F n[3], const F half[3]) {
		F reach {};
		for (int i = 0; i < 3; ++i)
			reach = reach + (n[i] < F {} ? -n[i] : n[i]) * half[i];
		const F len = reach + F::from_int(1);
		const F q[3] = { p[0] - n[0] * len, p[1] - n[1] * len, p[2] - n[2] * len };
		const hopbsp::hull_trace<F> ray = hopbsp::hull_sweep(h, p, q, hopbsp::BLOCK_SOLID);
		const F depth = reach - ray.fraction * len;
		return depth > hopbsp::hull_math<F>::lit(hopbsp::DIST_EPSILON) ? depth : F {}; // map units
	}

	// A start inside the hull: hop-godot's answer (hull_push_out), the traced point's way out,
	// plus, on hull 0, how far the box reaches past it along that way.
	static void inside(hop::lite::trace_hit<F> & result, const hopbsp::hull<F> & h, const F p[3], const F half[3], const F extent[3]) {
		result.hit = true;
		result.time = F {};
		result.user_id = hit_map;
		F n[3], depth {};
		if (hopbsp::hull_push_out(h, h.root, p, hopbsp::BLOCK_SOLID, extent, n, depth)) {
			for (int i = 0; i < 3; ++i) // half is zero on a sized hull: its tree has the box in it
				depth = depth + (n[i] < F {} ? -n[i] : n[i]) * half[i];
			result.normal = { n[0], n[1], n[2] };
			result.depth = to_metres(depth);
		} else {
			// The box overlaps a surface its centre is clear of, or is buried with no way out
			// found: in contact, no depth to give. Up, the way a fallen thing gets out.
			result.normal = { F {}, F {}, F::from_int(1) };
		}
	}
};

} // namespace lite_world
