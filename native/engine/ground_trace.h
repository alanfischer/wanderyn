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
		f.cell[k] = F::from_raw(k == 0 ? -h.cell : h.cell); // its columns run along -x
	}
	f.top = F::from_raw(h.top);
	return f;
}

// Q16 map units: the surface's height under x and z (y here), and its slope (rise per unit,
// Q16) along each. Off the grid, the nearest edge cell's plane.
inline int32_t height(const field & f, int32_t x, int32_t y, int32_t * dx = nullptr, int32_t * dy = nullptr) {
	const F u = f.cells(0, F::from_raw(x)), v = f.cells(1, F::from_raw(y));
	const hopbsp::field_plane<F> p = hopbsp::field_plane_at(f, u, v);
	if (dx) {
		*dx = (p.a / f.cell[0]).raw;
		*dy = (p.b / f.cell[1]).raw;
	}
	return p.at(u, v).raw;
}

// The surface's normal at x and z (y here), Q16 map units: up, unit length.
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

// Does the ground stand between a and b? A sweep's answer without where or how, and far sooner on
// a long line: a creature's sight across the island took the GBA 20 ms by sweep, which stops at
// each cell. This looks at a few points along it, where ground over the line blocks it, then
// for ground as high as the line in the cells about each stretch, halving those it can't tell.
// Only what is so by sight_margin, far more than either's rounding, is answered; the rest, and a
// line that starts in the ground or leaves the grid, is unsure: sweep it.
enum class sight { clear, blocked, unsure };

namespace sight_detail {
inline constexpr int32_t margin = 1 << 16; // Q16 map units
inline constexpr int first_bits = 4, last_bits = 8; // stretches: 1/16 of the line, down to 1/256

struct line {
	const field & f;
	int32_t u, v, z, du, dv, dz; // Q16: cells, and map units up

	static int32_t part(int32_t d, int k, int bits) { return static_cast<int32_t>((static_cast<int64_t>(d) * k) >> bits); }
	// The line's height over the ground, k / 2^bits along it.
	int32_t over(int k, int bits) const {
		const F pu = F::from_raw(u + part(du, k, bits)), pv = F::from_raw(v + part(dv, k, bits));
		return z + part(dz, k, bits) - hopbsp::field_plane_at(f, pu, pv).at(pu, pv).raw;
	}
	// Is all the ground in the cells about stretch k of 2^bits below it?
	bool above(int k, int bits) const {
		int32_t lo[2] = { u + part(du, k, bits), v + part(dv, k, bits) };
		int32_t hi[2] = { u + part(du, k + 1, bits), v + part(dv, k + 1, bits) };
		for (int i = 0; i < 2; ++i) {
			if (lo[i] > hi[i]) {
				const int32_t t = lo[i];
				lo[i] = hi[i];
				hi[i] = t;
			}
			lo[i] = (lo[i] - 64) >> 16; // the cells it is in, or by
			hi[i] = ((hi[i] + 64) >> 16) + 1;
		}
		const int32_t z0 = z + part(dz, k, bits), z1 = z + part(dz, k + 1, bits);
		const int32_t room = (z0 < z1 ? z0 : z1) - margin - f.heights.base.raw;
		if (room <= 0)
			return false;
		// The stored rectangle's part of them: the rest is at base.
		const heights & h = f.heights;
		const int x0 = lo[0] > h.x0 ? lo[0] - h.x0 : 0, x1 = hi[0] - h.x0 < h.w ? hi[0] - h.x0 : h.w - 1;
		const int y0 = lo[1] > h.y0 ? lo[1] - h.y0 : 0, y1 = hi[1] - h.y0 < h.d ? hi[1] - h.y0 : h.d - 1;
		int32_t most = -1; // the highest of them, in the floor's steps
		for (int y = y0; y <= y1; ++y) {
			const uint16_t * row = h.v + y * h.w;
			for (int x = x0; x <= x1; ++x)
				most = row[x] > most ? row[x] : most;
		}
		return (most + 1) * h.step.raw <= room;
	}
	sight stretch(int k, int bits) const {
		if (above(k, bits))
			return sight::clear;
		if (bits == last_bits)
			return sight::unsure;
		if (over(2 * k + 1, bits + 1) < -margin)
			return sight::blocked;
		const sight s = stretch(2 * k, bits + 1);
		if (s == sight::blocked)
			return s;
		const sight t = stretch(2 * k + 1, bits + 1);
		return t == sight::clear ? s : t;
	}
};
} // namespace sight_detail

inline sight sight_line(const field & f, const F a[3], const F b[3]) {
	using namespace sight_detail;
	const F u0 = f.cells(0, a[0]), v0 = f.cells(1, a[2]), u1 = f.cells(0, b[0]), v1 = f.cells(1, b[2]);
	const int32_t w = (f.width - 1) << 16, d = (f.depth - 1) << 16;
	for (int32_t c : { u0.raw, u1.raw })
		if (c <= 0 || c >= w)
			return sight::unsure;
	for (int32_t c : { v0.raw, v1.raw })
		if (c <= 0 || c >= d)
			return sight::unsure;
	const line l { f, u0.raw, v0.raw, a[1].raw, u1.raw - u0.raw, v1.raw - v0.raw, b[1].raw - a[1].raw };
	if (l.over(0, 0) < margin)
		return sight::unsure;
	for (int k = 1; k <= 1 << first_bits; ++k)
		if (l.over(k, first_bits) < -margin)
			return sight::blocked;
	bool sure = true;
	for (int k = 0; k < 1 << first_bits; ++k) {
		const sight s = l.stretch(k, first_bits);
		if (s == sight::blocked)
			return s;
		sure = sure && s == sight::clear;
	}
	return sure ? sight::clear : sight::unsure;
}

} // namespace ground_trace
