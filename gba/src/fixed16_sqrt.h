// fixed16's exact square root, floor(sqrt(raw · 2^16)): what hop's fixed16 sqrt gives, and
// what its HOP_FIXED16_SQRT_RAW hook must give. The GBA's self-test checks gba_sqrt16
// (fixed16_gba.s) against it; hop's own can't be the reference there, as the hook replaces it.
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
