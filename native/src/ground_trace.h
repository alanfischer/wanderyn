// Walking on the island's ground: a sweep against its floor (map::ground), in fixed16, as
// hop's hull trace answers for the BSP. lite_world.h's level takes whichever of the two the move
// hits first.
//
// The trace is hop-godot's heightfield hull (src/hop_heightfield_hull.h there), the one the game
// traces its terrain with on the PC, here in fixed16. A box is swept as its centre over its
// hull's grid, the floor grown by the hull's footprint (map::ground_hull, baked by
// tools/grow_ground.cpp): so it stands on the highest floor under its footprint, as GoldSrc's
// player stands on a BSP, and never sinks into a slope. Hull 0 is the floor itself, for points.
// The surface between a grid's points is two triangles a cell, split along (i, j)-(i+1, j+1).
//
// Below the water's level (the ground's lowest height) is water.
//
// Integer arithmetic throughout, so the GBA and the PC agree bit for bit.
#pragma once
#include <stdint.h>

#include <hop_heightfield_hull.h>

#include "map.h"

namespace ground_trace {

using F = hop::fixed16;

// A grid's heights, read in place: base + step * v inside the stored rectangle, base outside.
struct heights {
	const uint16_t * v = nullptr;
	int x0 = 0, y0 = 0, w = 0, d = 0;
	F base {}, step {};

	F at(int i, int j) const {
		const unsigned c = static_cast<unsigned>(i - x0), r = static_cast<unsigned>(j - y0);
		return c < static_cast<unsigned>(w) && r < static_cast<unsigned>(d) ? base + step * static_cast<int>(v[r * w + c])
		                                                                     : base;
	}
};

using field = hopbsp::heightfield<F, heights>;

// The grid a hull walks on: hopbsp's hull numbers, 0 the point's, 3 the same as 1.
inline field field_of(const map::ground & g, int hull) {
	const map::ground_hull & h = g.hulls()[hull == 3 ? 1 : hull];
	const uint8_t * base = reinterpret_cast<const uint8_t *>(&g);
	field f;
	f.heights.v = reinterpret_cast<const uint16_t *>(base + h.offset);
	f.heights.x0 = h.x0;
	f.heights.y0 = h.y0;
	f.heights.w = h.w;
	f.heights.d = h.d;
	f.heights.base = F::from_raw(h.base);
	f.heights.step = F::from_raw(h.step);
	f.width = h.width;
	f.depth = h.depth;
	for (int k = 0; k < 2; ++k) {
		f.origin[k] = F::from_raw(h.origin[k]);
		f.cell[k] = F::from_raw(h.cell);
	}
	f.top = F::from_raw(h.top);
	return f;
}

// Q16 map units: the surface's height under (x, y), and its slope (rise per unit, Q16) along x
// and y. Off the grid, the nearest edge cell's plane.
inline int32_t height(const field & f, int32_t x, int32_t y, int32_t * dx = nullptr, int32_t * dy = nullptr) {
	const F u = f.cells(0, F::from_raw(x)), v = f.cells(1, F::from_raw(y));
	const hopbsp::field_plane<F> p = hopbsp::field_plane_at(f, u, v);
	if (dx) {
		*dx = (p.a / f.cell[0]).raw;
		*dy = (p.b / f.cell[1]).raw;
	}
	return p.at(u, v).raw;
}

// The surface's normal at (x, y), Q16 map units: up, unit length.
inline void normal(const field & f, int32_t x, int32_t y, F n[3]) {
	hopbsp::field_normal(f, hopbsp::field_plane_at(f, f.cells(0, F::from_raw(x)), f.cells(1, F::from_raw(y))), n);
}

// The water's level: the ground's lowest height, where tools/ground.py lays the water.
inline F water_level(const map::ground & g) { return F::from_raw(g.base); }

// A hull's centre swept from a to b over its grid, with the hull's bottom `below` (Q16 units)
// under it: where it first meets the surface, as a hull trace, backed off it by DIST_EPSILON.
// A sweep that starts below the surface may rise but not sink further.
inline hopbsp::hull_trace<F> sweep(const field & f, const F a[3], const F b[3], int32_t below) {
	return hopbsp::heightfield_sweep(f, a, b, F::from_raw(below));
}

} // namespace ground_trace
