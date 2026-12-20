// The direction of a vector across the map, 1024 to a turn as the renderer's yaw is: 0 along +x,
// 256 along +y. Integer only: an octant, then atan t within it as 128 t + 44.5 t (1 - t) (in
// 1024ths of a turn), which is within a unit: plenty to pick a sprite's direction or turn
// a soldier.
#pragma once
#include <stdint.h>

inline int angle_of(int64_t dx, int64_t dy) {
	if (dx == 0 && dy == 0)
		return 0;
	const int64_t ax = dx < 0 ? -dx : dx, ay = dy < 0 ? -dy : dy;
	const bool steep = ay > ax; // nearer +-y than +-x
	int64_t lo = steep ? ax : ay, hi = steep ? ay : ax;
	while (hi >= (int64_t(1) << 46)) { // keep lo << 16 in range
		hi >>= 1;
		lo >>= 1;
	}
	const int64_t t = (lo << 16) / hi; // tan within the octant, Q16, 0 to 1
	int a = static_cast<int>((128 * t + (t * (65536 - t) >> 16) * 89 / 2 + 32768) >> 16);
	if (steep)
		a = 256 - a;
	if (dx < 0)
		a = 512 - a;
	if (dy < 0)
		a = 1024 - a;
	return a & 1023;
}
