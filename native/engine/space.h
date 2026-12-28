// Places, distances and directions for a game's things, in Godot's axes (x, y up, z) and the map's
// units: Q16, 40 to the metre. Yaws are Godot's rotation.y, 1024 to a turn: 0 faces -z, 256 -x.
// Q14 sines. Integer only, so
// every build agrees bit for bit.
#pragma once
#include <stdint.h>

namespace space {

constexpr int32_t metre = 40 << 16; // Q16 map units

// sin of a (1024 to a turn), Q14: a quarter wave by its own Taylor series, plenty for placing.
inline int32_t sin1024(int a) {
	a &= 1023;
	const bool neg = a >= 512;
	a &= 511;
	if (a > 256)
		a = 512 - a;
	// x in radians, Q14: a 2 pi / 1024
	const int64_t x = int64_t(a) * 102944 / 1024; // 2 pi in Q14 is 102944
	const int64_t x2 = x * x >> 14, x3 = x2 * x >> 14, x5 = x3 * x2 >> 14, x7 = x5 * x2 >> 14;
	const int32_t s = static_cast<int32_t>(x - x3 / 6 + x5 / 120 - x7 / 5040);
	return neg ? -s : s;
}
inline int32_t cos1024(int a) { return sin1024(a + 256); }
// The way yaw faces, Q14: along x, and along z. Its right is (-way_z, way_x).
inline int32_t way_x(int yaw) { return -sin1024(yaw); }
inline int32_t way_z(int yaw) { return -cos1024(yaw); }
// a times a Q14 number.
inline int32_t mul(int32_t a, int32_t q14) { return static_cast<int32_t>((int64_t(a) * q14) >> 14); }

// The square root of v, rounded down: v's top 32 bits' root, then the bits below it one by
// one, each a 32 x 32 -> 64 multiply (a 64-bit root bit by bit took the GBA's darklings a
// fifth of their time).
inline int64_t isqrt(int64_t v) {
	if (v <= 0)
		return 0;
	const uint64_t u = static_cast<uint64_t>(v);
	const int bits = 64 - __builtin_clzll(u);
	const int k = bits > 32 ? (bits - 31) / 2 : 0; // u >> 2k fits 32 bits
	uint32_t x = static_cast<uint32_t>(u >> (2 * k)), r = 0;
	for (uint32_t bit = uint32_t(1) << ((31 - __builtin_clz(x)) & ~1); bit; bit >>= 2) {
		if (x >= r + bit) {
			x -= r + bit;
			r = (r >> 1) + bit;
		} else {
			r >>= 1;
		}
	}
	// The root is from r << k to below (r + 1) << k: its low k bits, from the top.
	uint32_t root = r << k;
	for (int b = k - 1; b >= 0; b--) {
		const uint32_t t = root | (uint32_t(1) << b);
		if (uint64_t(t) * t <= u)
			root = t;
	}
	return root;
}
// A vector's length, in any order, Q16 map units: to a sixteenth of a unit, so its squares fit.
inline int64_t length(int64_t dx, int64_t dy, int64_t dz = 0) {
	return isqrt((dx >> 4) * (dx >> 4) + (dy >> 4) * (dy >> 4) + (dz >> 4) * (dz >> 4)) << 4;
}
// A length (never negative) in thousandths of a metre, rounded down: 1000 / metre is 25 / 65536.
inline int32_t thousandths(int64_t length) { return static_cast<int32_t>(length * 25 >> 16); }
inline int64_t distance(const int32_t a[3], const int32_t b[3], bool flat) {
	return length(int64_t(a[0]) - b[0], int64_t(a[2]) - b[2], flat ? 0 : int64_t(a[1]) - b[1]);
}
// Where the segment a to b first enters the box lo to hi (Q16 map units), into at; false if it
// misses it. at may be b.
inline bool segment_box(const int32_t a[3], const int32_t b[3], const int32_t lo[3], const int32_t hi[3], int32_t at[3]) {
	int64_t enter = 0, leave = 1 << 16; // Q16 of the way along
	for (int i = 0; i < 3; i++) {
		const int64_t d = int64_t(b[i]) - a[i];
		if (!d) {
			if (a[i] < lo[i] || a[i] > hi[i])
				return false;
			continue;
		}
		int64_t t0 = ((int64_t(lo[i]) - a[i]) << 16) / d, t1 = ((int64_t(hi[i]) - a[i]) << 16) / d;
		if (t0 > t1) {
			const int64_t t = t0;
			t0 = t1;
			t1 = t;
		}
		enter = t0 > enter ? t0 : enter;
		leave = t1 < leave ? t1 : leave;
		if (enter > leave)
			return false;
	}
	const int32_t from[3] = { a[0], a[1], a[2] };
	for (int i = 0; i < 3; i++)
		at[i] = from[i] + static_cast<int32_t>(((int64_t(b[i]) - from[i]) * enter) >> 16);
	return true;
}
// yaw (Q8) toward target (1024 to a turn) closing rate times the gap a second.
inline void turn(int & yaw, int target, int64_t rate, int64_t dt_ms) {
	int gap = ((target << 8) - yaw) & 0x3FFFF;
	if (gap >= 0x20000)
		gap -= 0x40000;
	const int64_t k = rate * dt_ms; // of 1000
	yaw += k >= 1000 ? gap : gap * static_cast<int>(k) / 1000;
	yaw &= 0x3FFFF;
}

// Where to draw what was at was a tick ago and is at now: a (Q16) of the way between; or at now
// if it went further than anything goes in a tick (it was put there: it came, or a shot flew
// from a new place).
inline void between(const int32_t was[3], const int32_t now[3], int32_t a, int32_t out[3]) {
	int64_t d[3];
	for (int i = 0; i < 3; i++) {
		d[i] = int64_t(now[i]) - was[i];
		if (d[i] > 2 * metre || d[i] < -2 * metre) {
			for (int j = 0; j < 3; j++)
				out[j] = now[j];
			return;
		}
	}
	for (int i = 0; i < 3; i++)
		out[i] = was[i] + static_cast<int32_t>((d[i] * a) >> 16);
}

// Dice: the same rolls on every machine from the same seed.
struct dice {
	uint32_t seed = 12345;
	// A number from lo to hi, Q14 or any other small range.
	int32_t roll(int32_t lo, int32_t hi) {
		seed = seed * 1103515245u + 12345u;
		return lo + static_cast<int32_t>((seed >> 16) % static_cast<uint32_t>(hi - lo + 1));
	}
};

} // namespace space
