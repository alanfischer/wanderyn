// fixed16's exact square root, floor(sqrt(raw · 2^16)), for hop's HOP_FIXED16_SQRT_RAW hook.
//
// hop's own fixed16 sqrt is three Newton steps, which can land a little over the exact root.
// The GBA's is gba_sqrt16 (fixed16_gba.s), which is exact; this is the same function in
// portable C, for the PC build of the bench (so the two still agree bit for bit) and for the
// GBA's self-test of gba_sqrt16:
//
//   -include fixed16_sqrt.h -DHOP_FIXED16_SQRT_RAW=fixed16_sqrt_floor
#pragma once
#include <stdint.h>

// Digit by digit: raw's 16 bit pairs, then the 8 pairs of zeros of the · 2^16. The remainder
// stays under 2 · root + 1 < 2^25, so 32 bits are enough.
inline int32_t fixed16_sqrt_floor(int32_t raw) {
	if (raw <= 0)
		return 0;
	uint32_t n = static_cast<uint32_t>(raw), root = 0, rem = 0;
	for (int pair = 0; pair < 24; ++pair) {
		rem = (rem << 2) | (n >> 30);
		n <<= 2;
		root <<= 1;
		const uint32_t trial = (root << 1) | 1u;
		if (rem >= trial) {
			rem -= trial;
			root |= 1u;
		}
	}
	return static_cast<int32_t>(root);
}
