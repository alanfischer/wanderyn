// The angle of a vector, 1024 to a turn: 0 along its first part, 256 along its second; and the yaw
// that faces a way across the map (yaw_of). Integer only: an octant, then atan t within it as 128 t + 44.5 t (1 - t) (in
// 1024ths of a turn), which is within a unit: plenty to pick a sprite's direction or turn
// a soldier.
#pragma once
#include <stdint.h>

// (a << 16) / b, whose quotient fits: by hop's divide where the platform has its own (the GBA's, in
// ARM code in IWRAM, a fraction of a 64-bit one's time), the same bits.
inline int32_t div16_fits(int32_t a, int32_t b) {
#ifdef HOP_FIXED16_DIV_RAW
	return HOP_FIXED16_DIV_RAW(a, b);
#else
	return static_cast<int32_t>((static_cast<int64_t>(a) << 16) / b);
#endif
}

// The same for any a of either sign no farther from 0 than b, or little more: a part of b.
inline int32_t ratio16(int64_t a, int64_t b) {
	return b <= INT32_MAX ? div16_fits(static_cast<int32_t>(a), static_cast<int32_t>(b)) : static_cast<int32_t>((a << 16) / b);
}

// And for any a >= 0 and b > 0, floored, however large the quotient.
inline int64_t div16(int64_t a, int64_t b) {
	return a <= INT32_MAX && b <= INT32_MAX && (a >> 16) < b ? div16_fits(static_cast<int32_t>(a), static_cast<int32_t>(b))
	                                                         : (a << 16) / b;
}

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
	const int32_t t = ratio16(lo, hi); // tan within the octant, Q16, 0 to 1
	int a = (128 * t + (t * (65536 - t) >> 16) * 89 / 2 + 32768) >> 16;
	if (steep)
		a = 256 - a;
	if (dx < 0)
		a = 512 - a;
	if (dy < 0)
		a = 1024 - a;
	return a & 1023;
}

// The yaw, as Godot's rotation.y, that faces (dx, dz): 0 along -z, 256 along -x.
inline int yaw_of(int64_t dx, int64_t dz) { return angle_of(-dz, -dx); }
