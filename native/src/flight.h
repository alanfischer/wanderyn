// The free camera's controls, one copy for every build that has them: the renderer ROM
// (gba/src/main_gba.cpp), the walk ROM (gba/src/walk_main.cpp) and the calculator
// (cg50/src/demo.cpp). Turning and looking up and down, and flying through walls. Each build reads
// its own keys and clock; the arithmetic is here.
//
// Speeds: half a turn a second, looking up and down at half that, and flying at 256 map units a
// second. Angles are Q8 (1024 << 8 to a turn); positions Q16 map units.
#pragma once
#include <stdint.h>

#include "render.h"
#include "tables.h"

namespace flight {

// This frame's turn (Q8 angle units) for dt ticks of a clock of hz ticks a second.
template <uint32_t hz>
constexpr int32_t turn_for(uint32_t dt) {
	return static_cast<int32_t>((static_cast<uint64_t>(dt) * (512 << 8)) / hz);
}
// This frame's flight (Q16 map units) for dt ticks of a clock of hz ticks a second.
template <uint32_t hz>
constexpr int32_t step_for(uint32_t dt) {
	return static_cast<int32_t>((static_cast<uint64_t>(dt) * (256 << 16)) / hz);
}

// Where the camera faces, finer than the camera keeps it.
struct aim {
	int32_t yaw8, pitch8;

	static aim of(const renderer::camera & c) { return aim { c.yaw << 8, c.pitch << 8 }; }

	// dir: 1 turns left, -1 right.
	void turn(int dir, int32_t turn) { yaw8 += dir * turn; }
	// dir: 1 looks up, -1 down, at half the turn; never past 200 (about 70 degrees) either way.
	void tilt(int dir, int32_t turn) {
		pitch8 += dir * (turn / 2);
		if (pitch8 > (200 << 8))
			pitch8 = 200 << 8;
		if (pitch8 < -(200 << 8))
			pitch8 = -(200 << 8);
	}
	int yaw() const { return (yaw8 >> 8) & 1023; }
	int pitch() const { return pitch8 >> 8; }
	void onto(renderer::camera & c) const {
		c.yaw = yaw();
		c.pitch = pitch();
	}
};

// Flying: forward along the view (pitch too), side to the right, up straight up; each -1, 0 or 1,
// step this frame's flight.
inline void fly(renderer::camera & c, int32_t step, int forward, int side, int up) {
	const int32_t cy = sin_q14[c.yaw + 256], sy = sin_q14[c.yaw];
	const int32_t cp = sin_q14[(c.pitch & 1023) + 256], sp = sin_q14[c.pitch & 1023];
	const int32_t fwd = forward * step, right = side * step;
	// forward = (cy cp, sy cp, sp), right = (sy, -cy, 0)
	c.pos[0] += static_cast<int32_t>(
	    (static_cast<int64_t>(fwd) * ((cy * cp) >> 14) + static_cast<int64_t>(right) * sy) >> 14);
	c.pos[1] += static_cast<int32_t>(
	    (static_cast<int64_t>(fwd) * ((sy * cp) >> 14) - static_cast<int64_t>(right) * cy) >> 14);
	c.pos[2] += static_cast<int32_t>((static_cast<int64_t>(fwd) * sp) >> 14) + up * step;
}

// -1, 0 or 1 from a pair of keys.
inline int axis(bool plus, bool minus) { return (plus ? 1 : 0) - (minus ? 1 : 0); }

} // namespace flight
