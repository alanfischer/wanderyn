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
// the mover's low corner on the hull's. Against the ground (ground_trace.h) the same hull picks
// the grid: a sized hull's centre over the floor grown by its footprint, so the box stands on the
// highest floor under it; hull 0's, the point under its middle; its box's depth below its centre
// either way.
//
// Integer arithmetic throughout, so the GBA and the PC agree bit for bit.
#pragma once
#include <stdint.h>

#include <string.h>

#include <hop/lite.h>
#include <hop_bsp_hull.h>

#include "ground_trace.h"
#include "map.h"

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
inline void to_units(const vec & m, F u[3]) {
	for (int i = 0; i < 3; ++i)
		u[i] = to_units(m[i]);
}

// GoldSrc's hull for a box this many units across (x) and tall: hopbsp::hull_for_size, in
// integers, so the GBA needs no floats for it. trace_solid rounds the box first: a size from
// metres is a hair off its map units (0.4 m is 15.9998 units), and a player's 32-unit box read
// as 31.9995 took hull 0.
inline int hull_for_size(F sx, F sz) {
	if (sx < F::from_int(32))
		return 0;
	if (sx <= F::from_int(36))
		return sz <= F::from_int(36) ? 3 : 1;
	return 2;
}

// hopbsp::HULL_SIZES's half extents, in integers: that table is doubles.
inline constexpr int hull_half[4][3] = { { 0, 0, 0 }, { 16, 16, 36 }, { 32, 32, 32 }, { 16, 16, 18 } };

// The level's bound in map units, for level's constructor: the BSP's root node, and the
// ground's grid.
inline void bound_of(const uint8_t * blob, const map::ground * g, F mins[3], F maxs[3]) {
	map::header h;
	memcpy(&h, blob, sizeof h);
	map::node root;
	memcpy(&root, blob + h.sec[map::sec_nodes].offset, sizeof root);
	for (int i = 0; i < 3; ++i) {
		mins[i] = F::from_int(root.mins[i] - 64);
		maxs[i] = F::from_int(root.maxs[i] + 64);
	}
	if (g) {
		const int32_t span = g->cell * g->size;
		for (int i = 0; i < 2; ++i) {
			if (F::from_raw(g->corner[i]) < mins[i])
				mins[i] = F::from_raw(g->corner[i]);
			if (F::from_raw(g->corner[i] + span) > maxs[i])
				maxs[i] = F::from_raw(g->corner[i] + span);
		}
		if (F::from_raw(g->floor_base - (64 << 16)) < mins[2])
			mins[2] = F::from_raw(g->floor_base - (64 << 16));
	}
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
	level() = default; // nothing, until one is assigned to it

	// Is the point u (map units) in liquid: water, slime or lava in the BSP, or below the
	// ground's water level? In map units, as pmove asks, so the answer is the level's own and
	// not a metre's rounding off it.
	bool liquid_at(const F u[3]) const {
		if (ground_ && u[2] < ground_trace::water_level(*ground_))
			return true;
		const int c = hopbsp::hull_point_contents(hulls_[0], hulls_[0].root, u);
		return c <= hop_bsp::CONTENTS_WATER && c >= hop_bsp::CONTENTS_LAVA;
	}

	int traces = 0; // hull sweeps, for the bench

	void get_bound(hop::aa_box<F> & result) override { result = bound_; }

	void trace_segment(hop::lite::trace_hit<F> & result, const hop::segment<F> & seg) override {
		trace_solid(result, hop::lite::collider<F> {}, seg);
	}

	void trace_solid(hop::lite::trace_hit<F> & result, const hop::lite::collider<F> & c, const hop::segment<F> & seg) override {
		++traces;
		result = hop::lite::trace_hit<F> {};
		// The collider's box (half extents in map units) and the move, from its centre. The box
		// to 1/256 unit: in metres a box is a hair off its units (a player's 36 is 35.9998), and
		// the ground's sweep and hull 1 then start that hair off the walk's.
		F e[3], a[3], b[3], d[3];
		to_units(vec(c.half.x + c.radius, c.half.y + c.radius, c.half.z + c.radius), e);
		for (F & x : e)
			x = F::from_raw((x.raw + 128) & ~255);
		to_units(seg.origin, a);
		to_units(seg.direction, d);
		for (int i = 0; i < 3; ++i)
			b[i] = a[i] + d[i];
		trace_map(result, a, b, d, e);
		if (ground_ && !(result.hit && result.time == F {} && result.depth > F {}))
			trace_ground(result, ground_trace::field_of(*ground_, hull_for_size(e[0] + e[0], e[2] + e[2])), a, b, d,
			             e[2].raw);
	}

private:
	// A move into a surface it touches by less than this (map units) is along it.
	static constexpr F along_slop = F::from_raw(256); // 1/256 unit
	// Feet closer to the ground than this (Q16 units) touch it.
	static constexpr int32_t ground_skin = 1024; // 1/64 unit

	const hopbsp::hull<F> * hulls_ = nullptr;
	const map::ground * ground_ = nullptr;
	hop::aa_box<F> bound_;

	static F into(const F d[3], const F n[3]) { return d[0] * n[0] + d[1] * n[1] + d[2] * n[2]; }

	// The trace from a to b moved along n, past `depth` (map units) and twice DIST_EPSILON.
	static void nudge_off(F a[3], F b[3], const F n[3], F depth) {
		const F off = depth + hopbsp::hull_math<F>::lit(hopbsp::DIST_EPSILON * 2);
		for (int i = 0; i < 3; ++i) {
			a[i] = a[i] + n[i] * off;
			b[i] = b[i] + n[i] * off;
		}
	}

	// The BSP: the box e moving from a to b (its centre; d = b - a), on its hull.
	void trace_map(hop::lite::trace_hit<F> & result, const F a0[3], const F b0[3], const F d[3], const F e[3]) {
		// Hull 0 is expanded by the box as it is walked; a sized hull has its box in its tree,
		// and is traced from the point that puts the mover's low corner on the hull's. extent:
		// the box the hull behaves as, for a push-out.
		const int hi = hull_for_size(e[0] + e[0], e[2] + e[2]);
		const hopbsp::hull<F> & h = hulls_[hi];
		const bool has_box = hi == 0 && (e[0].raw | e[1].raw | e[2].raw) != 0;
		const F none[3] = {};
		const F * half = hi == 0 ? e : none;
		F extent[3], a[3], b[3];
		for (int i = 0; i < 3; ++i) {
			extent[i] = hi == 0 ? e[i] : F::from_int(hull_half[hi][i]);
			a[i] = a0[i] + extent[i] - e[i];
			b[i] = b0[i] + extent[i] - e[i];
		}
		// A body touching a surface and moving along it, or off it, isn't blocked by it (the
		// traceable's rule), but the walk stops there, at time 0, and says nothing of what is
		// ahead: a creature sliding along a wall went through the floor beyond. So trace again
		// from just off the surface it touches (past how far the box is sunk in it, and twice
		// DIST_EPSILON): an ordinary trace from outside it, which finds what the move meets.
		// Twice, for a body on a floor and along a wall. The body stays where it is, sunk in
		// or not: a move into the surface pushes it out.
		//
		// The same for a box that starts inside the hull, a hair into a wall, and moves along
		// it or off it: its way out would hide the floor under it, and a player walking along a
		// wall on ww_2fort sank through the floor. From past the way out; and if the move meets
		// nothing from there, the way out from where it was, which lite pushes it out along.
		hopbsp::hull_trace<F> tr;
		bool along = false;
		bool sunk = false; // started inside, moving along or off its way out
		F sunk_at[3];
		for (int nudge = 0;; ++nudge) {
			tr = has_box ? hopbsp::hull_sweep_box(h, a, b, hopbsp::BLOCK_SOLID, half, F {})
			             : hopbsp::hull_sweep(h, a, b, hopbsp::BLOCK_SOLID);
			F n[3], depth {};
			if ((tr.allsolid || tr.exited) && nudge < 2 &&
			    hopbsp::hull_push_out(h, h.root, a, hopbsp::BLOCK_SOLID, extent, n, depth) && into(d, n) >= -along_slop) {
				if (!sunk)
					for (int i = 0; i < 3; ++i)
						sunk_at[i] = a[i];
				sunk = true;
				nudge_off(a, b, n, depth + hopbsp::hull_math<F>::support(n, half));
				continue;
			}
			along = !tr.allsolid && !tr.exited && tr.hit && tr.fraction == F {} && into(d, tr.normal) >= -along_slop;
			if (!along || nudge == 2)
				break;
			nudge_off(a, b, tr.normal, has_box ? box_depth(h, a, tr.normal, half) : F {});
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
		} else if (sunk && !tr.hit) {
			inside(result, h, sunk_at, half, extent);
		} else if (tr.hit) {
			result.hit = true;
			result.time = tr.fraction;
			result.normal = { tr.normal[0], tr.normal[1], tr.normal[2] };
			result.user_id = hit_map;
			if (has_box && tr.fraction == F {})
				result.depth = to_metres(box_depth(h, a, tr.normal, half));
		}
	}

	// The ground: the centre over its hull's grid, `below` (Q16 units) under it. Its sweep stops
	// DIST_EPSILON clear of the surface; one that starts under it stops where it would sink
	// further.
	void trace_ground(hop::lite::trace_hit<F> & result, const ground_trace::field & f, const F a[3], const F b[3],
	                  const F d[3], int32_t below) {
		int32_t dx, dy;
		const int32_t clear = a[2].raw - below - ground_trace::height(f, a[0].raw, a[1].raw, &dx, &dy);
		if (clear < ground_skin) {
			// Touching it, or in it, and moving along it or off it: not blocked by it (the
			// traceable's rule), and lite drops such a hit. But reported, the touch would hide
			// whatever the move does meet: a player standing on the fort's ground walked through
			// its walls. (The sweep stops at its last clear sample, and the height's rounding alone
			// makes flat ground rise by a hair.) So sweep from the feet raised to a skin above it,
			// which finds the ground only where it truly rises ahead.
			//
			// Along or off, against the normal unnormalised, (-dx, -dy, 1): at least unit length,
			// so a move it calls along is along the normal too, and no root or divide is needed.
			// On a steep slope one just into the normal can read as into this: lite keeps that hit.
			const F m[3] = { F::from_raw(-dx), F::from_raw(-dy), F::from_int(1) };
			if (into(d, m) >= -along_slop) {
				sweep_ground(result, f, a, b, d, below - (ground_skin - clear));
				return;
			}
		}
		if (clear < 0) {
			F n[3];
			ground_trace::normal(f, a[0].raw, a[1].raw, n);
			result.hit = true;
			result.time = F {};
			result.normal = { n[0], n[1], n[2] };
			result.depth = to_metres(F::from_raw(-clear) * n[2]); // the rise, along the normal
			result.user_id = hit_ground;
			return;
		}
		sweep_ground(result, f, a, b, d, below);
	}

	// The ground's sweep, from feet `below` (Q16 units) under a: into result, if it comes first.
	void sweep_ground(hop::lite::trace_hit<F> & result, const ground_trace::field & f, const F a[3], const F b[3],
	                  const F d[3], int32_t below) {
		const hopbsp::hull_trace<F> g = ground_trace::sweep(f, a, b, below);
		// Both at once (a body in the crease of a rock and the ground): the one the move goes
		// into harder. lite takes that one's part of the velocity off and sweeps again, and
		// meets the other: in a few passes, along the crease. Always the map's, the ground's
		// part was never taken off, and the body hung there gathering gravity.
		const F mn[3] = { result.normal.x, result.normal.y, result.normal.z };
		if (g.hit && (!result.hit || g.fraction < result.time ||
		              (g.fraction == result.time && into(d, g.normal) < into(d, mn)))) {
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
		const F reach = hopbsp::hull_math<F>::support(n, half);
		const F len = reach + F::from_int(1);
		const F q[3] = { p[0] - n[0] * len, p[1] - n[1] * len, p[2] - n[2] * len };
		const hopbsp::hull_trace<F> ray = hopbsp::hull_sweep(h, p, q, hopbsp::BLOCK_SOLID);
		const F depth = reach - ray.fraction * len;
		return depth > hopbsp::hull_math<F>::lit(hopbsp::DIST_EPSILON) ? depth : F {}; // map units
	}

	// A start inside the hull: hop-godot's answer (hull_push_out), the traced point's way out,
	// plus, on hull 0, how far the box reaches past it along that way (half is zero on a sized
	// hull: its tree has the box in it).
	static void inside(hop::lite::trace_hit<F> & result, const hopbsp::hull<F> & h, const F p[3], const F half[3], const F extent[3]) {
		result.hit = true;
		result.time = F {};
		result.user_id = hit_map;
		F n[3], depth {};
		if (hopbsp::hull_push_out(h, h.root, p, hopbsp::BLOCK_SOLID, extent, n, depth)) {
			result.normal = { n[0], n[1], n[2] };
			result.depth = to_metres(depth + hopbsp::hull_math<F>::support(n, half));
		} else {
			// The box overlaps a surface its centre is clear of, or is buried with no way out
			// found: in contact, no depth to give. Up, the way a fallen thing gets out.
			result.normal = { F {}, F {}, F::from_int(1) };
		}
	}
};

} // namespace lite_world
