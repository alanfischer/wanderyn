// The level as hop::lite sees it: the BSP's hulls and, on the island, its ground, as one
// hop::lite::traceable. A lite simulator made with HasTraceable sweeps its bodies against this as
// well as against each other, so darklings, arrows and the player meet the walls, the terrain
// and one another through the same simulator.
//
// The traceables are hop-godot's (src/hop_bsp_lite_traceable.h, hop_heightfield_lite_traceable.h,
// and hop_lite_level.h, which makes one of the two, and says how they meet lite's rules). This is
// Wanderyn's part: its map's hulls, its ground read in place from the ROM (ground_trace.h), the
// level's bound, and its scale, 40 units to the metre.
//
// Integer arithmetic throughout, so the GBA and the PC agree bit for bit.
#pragma once
#include <stdint.h>
#include <string.h>

#include <hop/lite.h>
#include <hop_bsp_lite_traceable.h>
#include <hop_heightfield_lite_traceable.h>
#include <hop_lite_level.h>

#include "ground_trace.h"
#include "map.h"

namespace lite_world {

using F = hop::fixed16;
using vec = hop::vec3<F>;

static_assert(hopbsp::up_axis == 1, "the native builds use Godot's axes, y up: build with -DHOPBSP_UP=1 -DPMOVE_UP=1");

inline constexpr int32_t units_per_metre = 40;
using units = hopbsp::lite_units<units_per_metre>;

// Metres to map units: exact. In range to ±819 m, past any map.
inline F to_units(F m) { return units::to_units(m); }
inline void to_units(const vec & m, F u[3]) { units::to_units(m, u); }
// Map units to metres, to the nearest raw.
inline F to_metres(F u) { return units::to_metres(u); }
inline vec to_metres(const F u[3]) { return units::to_metres(u); }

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
		const int32_t lo[2] = { g->corner[0] - span, g->corner[1] }; // its columns run along -x
		for (int k = 0; k < 2; ++k) {
			const int i = 2 * k; // x, z
			if (F::from_raw(lo[k]) < mins[i])
				mins[i] = F::from_raw(lo[k]);
			if (F::from_raw(lo[k] + span) > maxs[i])
				maxs[i] = F::from_raw(lo[k] + span);
		}
		if (F::from_raw(g->floor_base - (64 << 16)) < mins[1])
			mins[1] = F::from_raw(g->floor_base - (64 << 16));
	}
}

// The island's grids, one a hull, read in place from the blob.
struct ground_grids {
	const map::ground * g = nullptr;
	ground_trace::field grid(int hull) const { return ground_trace::field_of(*g, hull); }
};

using map_traceable = hopbsp::bsp_lite_traceable<units_per_metre>;
using ground_traceable = hopbsp::heightfield_lite_traceable<ground_trace::heights, ground_grids, units_per_metre>;

// The map's hulls and, on the island, its ground, as one traceable.
class level : public hopbsp::lite_level<map_traceable, ground_traceable, units_per_metre> {
public:
	// What a hit's user_id names.
	static constexpr uintptr_t hit_map = 1;
	static constexpr uintptr_t hit_ground = 2;

	// hulls: the map's four (hulls::load_hulls). ground: the island's, or null. mins, maxs: the
	// level's bound in map units (bound_of), for the world's cull.
	level(const hopbsp::hull<F> * hulls, const map::ground * ground, const F mins[3], const F maxs[3])
	    : lite_level(&map_, ground ? &ground_ : nullptr, mins, maxs), grids_ { ground }, map_(hulls, mins, maxs),
	      ground_(ground_grids { ground }, ground ? ground_trace::water_level(*ground) : F {}, mins, maxs) {
		map_.user_id = hit_map;
		ground_.user_id = hit_ground;
	}

	// Is a point's way from a to b (map units) clear of both? What a trace_segment would say, but
	// the ground asked by sight_line, which is far quicker along a long line.
	bool clear(const F a[3], const F b[3]) {
		const F d[3] = { b[0] - a[0], b[1] - a[1], b[2] - a[2] };
		hop::segment<F> seg;
		seg.origin = to_metres(a);
		seg.direction = to_metres(d);
		hop::lite::trace_hit<F> hit;
		const ground_trace::sight s = grids_.g ? ground_trace::sight_line(grids_.grid(0), a, b) : ground_trace::sight::unsure;
		if (s == ground_trace::sight::blocked)
			return false;
		if (s == ground_trace::sight::clear)
			map_.trace_segment(hit, seg);
		else
			trace_segment(hit, seg);
		return !hit.hit;
	}

	level(const level &) = delete; // it points at its own parts
	level & operator=(const level &) = delete;

private:
	ground_grids grids_;
	map_traceable map_;
	ground_traceable ground_;
};

} // namespace lite_world
