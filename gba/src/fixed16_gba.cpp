#include "fixed16_gba.h"

namespace {

int32_t reference(int32_t a, int32_t b) {
	if (b == 0)
		return a >= 0 ? INT32_MAX : INT32_MIN;
	return static_cast<int32_t>(static_cast<uint32_t>(static_cast<int64_t>(a) * 65536 / b));
}

uint32_t next(uint32_t & s) {
	s = s * 1664525u + 1013904223u;
	return s;
}

// A random value with a random number of significant bits and a random sign.
int32_t any(uint32_t & s) {
	uint32_t v = next(s) >> (next(s) >> 27);
	return static_cast<int32_t>(next(s) & 0x80000000u ? 0u - v : v);
}

} // namespace

extern "C" int32_t gba_div16_slow(int32_t a, int32_t b) {
	return static_cast<int32_t>(static_cast<uint32_t>(static_cast<int64_t>(a) * 65536 / b));
}

int gba_div16_self_test(int n) {
	static const int32_t edges[] = { 0,          1,           -1,         2,       -2,         65535,     65536,
	                                 -65536,     65537,       0x7FFF,     0x8000,  0x7FFFFFFF, INT32_MIN, INT32_MIN + 1,
	                                 0x40000000, -0x40000000, 0x00FFFFFF, 12345678 };
	int bad = 0;
	for (int32_t a : edges)
		for (int32_t b : edges)
			bad += gba_div16(a, b) != reference(a, b);
	uint32_t s = 1;
	for (int i = 0; i < n; ++i) {
		int32_t a = any(s), b = any(s);
		bad += gba_div16(a, b) != reference(a, b);
	}
	return bad;
}
