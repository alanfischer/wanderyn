// A frame's sprites (sprites.h's items), as a game hands them to the platform (app.h's sprites): the
// things that stand in the world first, the farthest first; then spots, and what the player holds,
// over them.
#pragma once
#include <stdint.h>
#include <string.h>

#include "sprites.h"

namespace sprites {

// Up to max things in the world, sorted as they are added, seen from eye.
template <int max>
class draw_list {
public:
	explicit draw_list(const int32_t eye[3]) : eye_(eye) {}

	// Column column of sheet sheet, facing yaw (1024 to a turn), its origin at pos (Q16 map units).
	void add(int sheet, int column, int yaw, const int32_t * pos) {
		const int64_t dx = int64_t(pos[0]) - eye_[0], dz = int64_t(pos[2]) - eye_[2];
		const int32_t ax = static_cast<int32_t>(dx >> 8), az = static_cast<int32_t>(dz >> 8);
		const int64_t dist = int64_t(ax) * ax + int64_t(az) * az;
		things_[n_] = thing { sheet, column, yaw, { pos[0], pos[1], pos[2] } };
		int i = n_;
		for (; i > 0 && order_[i - 1].dist < dist; i--)
			order_[i] = order_[i - 1];
		order_[i] = rank { dist, n_++ };
	}
	// They, the farthest first, into out (room for max). Returns how many.
	int onto(item * out) const {
		for (int i = 0; i < n_; i++) {
			const thing & it = things_[order_[i].thing];
			item & o = out[i];
			o = item {};
			o.sheet = static_cast<int16_t>(it.sheet);
			o.column = static_cast<int16_t>(it.column);
			o.dir = static_cast<uint8_t>(dir_of(it.yaw, it.pos, eye_));
			memcpy(o.feet, it.pos, sizeof o.feet);
		}
		return n_;
	}

private:
	struct thing {
		int sheet, column, yaw;
		int32_t pos[3];
	};
	struct rank {
		int64_t dist;
		int thing;
	};
	const int32_t * eye_;
	thing things_[max];
	rank order_[max]; // sorted, where moving the things would be slow
	int n_ = 0;
};

// A spot (sprites.h's spot()) as an item.
inline item spot_item(const int32_t * pos, int32_t radius, uint16_t colour, bool glow = false, int level = 256) {
	item o {};
	o.sheet = spot_sheet;
	memcpy(o.feet, pos, sizeof o.feet);
	o.radius = radius;
	o.colour = colour;
	o.glow = glow;
	o.level = static_cast<int16_t>(level);
	return o;
}

} // namespace sprites
