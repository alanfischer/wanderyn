// The floor under a place on the map, for putting things on it: the ground's (with its water), or
// the BSP's solid under it. Q16 map units.
#pragma once
#include <stdint.h>

#include "ground_trace.h"
#include "map.h"
#include "render.h"
#include "space.h"

namespace space {

class floor_finder {
public:
	// The floor of blob's map (the renderer's, loaded).
	void enter(const uint8_t * blob) {
		const map::ground * g = map::ground_of(blob);
		has_ground_ = g != nullptr;
		if (g) {
			ground_ = ground_trace::field_of(*g, 0);
			water_ = ground_trace::water_level(*g).raw;
		}
	}
	// Where the feet are at pos: on the ground, or (without one) on the map's floor under it, where
	// a creature falls to from its origin. (Not the origin less a hull's 36 units: a map may stand
	// its creatures lower over the floor, and they would sink into it, stuck until pmove let them
	// out.)
	int32_t feet_at(const int32_t pos[3]) const {
		if (has_ground_)
			return ground_trace::height(ground_, pos[0], pos[2]);
		int32_t p[3] = { pos[0], pos[1], pos[2] };
		drop(p);
		return p[1];
	}
	// pos falls until it meets the map's solid, or the ground or the water, a few metres at most.
	void drop(int32_t pos[3]) const {
		int32_t floor = pos[1] - 8 * metre;
		if (has_ground_) {
			const int32_t y = ground_trace::height(ground_, pos[0], pos[2]);
			floor = y > water_ ? y : water_;
		}
		const int32_t step = 1 << 16;
		int32_t p[3] = { pos[0], pos[1], pos[2] };
		while (p[1] - step > floor) {
			p[1] -= step;
			if (renderer::point_leaf(p) == 0) // into the solid: back to the floor's top
				break;
		}
		pos[1] = renderer::point_leaf(p) == 0 ? p[1] + step : p[1] > floor ? p[1] : floor;
	}

private:
	bool has_ground_ = false;
	ground_trace::field ground_ {};
	int32_t water_ = 0;
};

} // namespace space
