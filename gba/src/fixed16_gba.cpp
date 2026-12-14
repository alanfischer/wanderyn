#include "fixed16_gba.h"
#include "fixed16_sqrt.h"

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
		int32_t a, b;
		switch (i % 3) {
		case 0: // any sizes
			a = any(s);
			b = any(s);
			break;
		case 1: { // the largest quotients that fit: |a| just under |b| * 2^16
			const uint32_t m = (next(s) >> (next(s) >> 27)) | 1u;
			const uint64_t big = (static_cast<uint64_t>(m) << 16) - 1 - (next(s) >> 16);
			a = static_cast<int32_t>(big > 0x7FFFFFFFu ? 0x7FFFFFFFu - (next(s) >> 20) : big);
			b = static_cast<int32_t>(m);
			break;
		}
		default: // divisors at and beside powers of two
			a = any(s);
			b = static_cast<int32_t>((1u << (next(s) >> 27)) + (next(s) >> 30) - 1u);
			b = b ? b : 1;
			break;
		}
		if (next(s) & 0x80000000u)
			b = -b;
		bad += gba_div16(a, b) != reference(a, b);
	}
	return bad;
}

int gba_sqrt16_self_test(int n) {
	int bad = 0;
	for (int k = 0; k < 31; ++k) // every power of two and its neighbours, and the ends
		for (int32_t d = -2; d <= 2; ++d) {
			const int32_t raw = static_cast<int32_t>((1u << k) + static_cast<uint32_t>(d));
			bad += gba_sqrt16(raw) != fixed16_sqrt_floor(raw);
		}
	bad += gba_sqrt16(INT32_MAX) != fixed16_sqrt_floor(INT32_MAX);
	bad += gba_sqrt16(INT32_MIN) != 0;
	uint32_t s = 1;
	for (int i = 0; i < n; ++i) {
		int32_t raw = any(s);
		if (i & 1) { // and squares and their neighbours, where the root's last bit turns
			const uint64_t r = next(s) >> (9 + (next(s) >> 28)); // a root under 2^23
			raw = static_cast<int32_t>(static_cast<uint32_t>((r * r) >> 16) + (next(s) >> 30) - 1u);
		}
		bad += gba_sqrt16(raw) != fixed16_sqrt_floor(raw);
	}
	return bad;
}
