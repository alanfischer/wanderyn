// Walking on the island's ground: a sweep against its heightfield (map::ground), in fixed16, as
// hop's hull trace answers for the BSP. pmove.h's world takes whichever of the two the move hits
// first.
//
// The surface is the floor (the seabed under the water), bilinear between the cells' centres:
// smooth to walk on, where the renderer draws each cell flat. A body touches it at one point under its middle, its
// feet, so a 32-unit box can dip a corner into a slope (as far as the slope rises in 16 units). Below the water's level
// (the ground's lowest height) is water.
//
// Integer arithmetic throughout, so the GBA and the PC agree bit for bit.
#pragma once
#include <stdint.h>

#include <hop_bsp_hull.h>

#include "map.h"

namespace ground_trace {

using F = hop::fixed16;
using M = hopbsp::hull_math<F>;

// Q16 map units: the ground's height under (x, y), and its slope (rise per unit, Q16) along x and y.
inline int32_t height(const map::ground & g, int32_t x, int32_t y, int32_t * dx = nullptr, int32_t * dy = nullptr) {
	// In cells, Q16, from the first cell's centre.
	int32_t u = static_cast<int32_t>((static_cast<int64_t>(x - g.corner[0]) * g.inv_cell) >> 24) - 32768;
	int32_t v = static_cast<int32_t>((static_cast<int64_t>(y - g.corner[1]) * g.inv_cell) >> 24) - 32768;
	const int last = g.size - 2;
	int c = u >> 16, r = v >> 16;
	int32_t fu = u & 0xFFFF, fv = v & 0xFFFF;
	if (c < 0) {
		c = 0;
		fu = 0;
	} else if (c > last) {
		c = last;
		fu = 0xFFFF;
	}
	if (r < 0) {
		r = 0;
		fv = 0;
	} else if (r > last) {
		r = last;
		fv = 0xFFFF;
	}
	const uint8_t * row = g.floor() + (r << g.shift) + c;
	// Heights in steps; the blend in steps, Q16.
	const int32_t h00 = row[0], h10 = row[1], h01 = row[g.size], h11 = row[g.size + 1];
	const int32_t near = h00 * 65536 + (h10 - h00) * fu, far = h01 * 65536 + (h11 - h01) * fu;
	const int64_t steps = static_cast<int64_t>(near) * 65536 + static_cast<int64_t>(far - near) * fv; // Q32
	if (dx) { // steps a cell (Q16), times step (Q16 units) and inv_cell (Q24): Q16 units a unit
		const int32_t sx = (h10 - h00) * (65536 - fv) + (h11 - h01) * fv;
		const int32_t sy = far - near;
		*dx = static_cast<int32_t>((static_cast<int64_t>(sx) * g.floor_step >> 16) * g.inv_cell >> 24);
		*dy = static_cast<int32_t>((static_cast<int64_t>(sy) * g.floor_step >> 16) * g.inv_cell >> 24);
	}
	return g.floor_base + static_cast<int32_t>(((steps >> 16) * g.floor_step) >> 16);
}

// The ground's normal at (x, y), Q16 map units: up, unit length.
inline void normal(const map::ground & g, int32_t x, int32_t y, F n[3]) {
	int32_t dx, dy;
	height(g, x, y, &dx, &dy);
	n[0] = F::from_raw(-dx);
	n[1] = F::from_raw(-dy);
	n[2] = F::from_int(1);
	const F len = M::length(n);
	for (int i = 0; i < 3; ++i)
		n[i] = n[i] / len;
}

// The water's level: the ground's lowest height, where tools/ground.py lays the water.
inline F water_level(const map::ground & g) { return F::from_raw(g.base); }

// A point (or, with below the depth of the feet under it, a body) swept from a to b: where it
// first meets the ground, as a hull trace. A sweep that starts below the ground may rise but
// not sink further.
inline hopbsp::hull_trace<F> sweep(const map::ground & g, const F a[3], const F b[3], int32_t below) {
	hopbsp::hull_trace<F> tr;
	tr.allsolid = false;
	tr.fraction = F::from_int(1);
	for (int i = 0; i < 3; ++i)
		tr.endpos[i] = b[i];
	// Clearance at fraction t (Q16): the feet above the ground.
	auto at = [&](int32_t t, int32_t p[3]) {
		for (int i = 0; i < 3; ++i)
			p[i] = a[i].raw + static_cast<int32_t>((static_cast<int64_t>(b[i].raw - a[i].raw) * t) >> 16);
		return p[2] - below - height(g, p[0], p[1]);
	};
	int32_t p[3];
	const int32_t start = at(0, p);
	const int32_t floor = start < 0 ? start : 0;
	// Samples no more than 8 units apart across the ground.
	const int32_t ex = b[0].raw - a[0].raw, ey = b[1].raw - a[1].raw;
	const int32_t span = (ex < 0 ? -ex : ex) > (ey < 0 ? -ey : ey) ? (ex < 0 ? -ex : ex) : (ey < 0 ? -ey : ey);
	int n = (span >> 19) + 1;
	if (n > 64)
		n = 64;
	int32_t lo = 0, hi = -1;
	for (int k = 1; k <= n; ++k) {
		const int32_t t = k == n ? 65536 : static_cast<int32_t>((static_cast<int64_t>(k) << 16) / n);
		if (at(t, p) < floor) {
			hi = t;
			break;
		}
		lo = t;
	}
	if (hi < 0)
		return tr; // clear
	for (int k = 0; k < 10; ++k) { // to a sixty-fourth of the last step
		const int32_t mid = (lo + hi) >> 1;
		if (at(mid, p) < floor)
			hi = mid;
		else
			lo = mid;
	}
	at(lo, p);
	tr.fraction = F::from_raw(lo);
	for (int i = 0; i < 3; ++i)
		tr.endpos[i] = F::from_raw(p[i]);
	normal(g, p[0], p[1], tr.normal);
	tr.hit = true;
	return tr;
}

} // namespace ground_trace
