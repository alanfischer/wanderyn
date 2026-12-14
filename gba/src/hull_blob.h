// Reading tools/convert_hulls.py's hull blob and the trace set tools/trace_check writes, for
// spike 0b. Both are read in place: from ROM on the GBA, from a file's bytes on the PC.
#pragma once
#include <stdint.h>
#include <string.h>

#include "hull_trace.h"

namespace hulls {

// The four hulls of a hull blob, in fixed16. Returns false on a blob that isn't one.
inline bool load_hulls(const uint8_t * blob, hull<hop::fixed16> out[4]) {
	int32_t h[16];
	memcpy(h, blob, sizeof h);
	if (memcmp(blob, "HUL1", 4) != 0)
		return false;
	static_assert(sizeof(plane<hop::fixed16>) == 20 && sizeof(node) == 8, "the blob's record sizes");
	for (int i = 0; i < 4; ++i) {
		out[i].planes = reinterpret_cast<const plane<hop::fixed16> *>(blob + h[10]);
		out[i].node_count = h[2 + i];
		out[i].root = h[6 + i];
		out[i].nodes = reinterpret_cast<const node *>(blob + h[11 + i]);
	}
	return true;
}

// One trace of the set: which hull, what blocks it, and its segment and box in Q16.16.
struct trace_input {
	int32_t hull;
	int32_t blocking;
	int32_t start[3];
	int32_t end[3];
	int32_t half[3]; // all zero for a point sweep
};

inline int trace_count(const uint8_t * set) {
	int32_t n;
	memcpy(&n, set + 4, 4);
	return memcmp(set, "TRC1", 4) == 0 ? n : 0;
}
inline const trace_input * traces(const uint8_t * set) { return reinterpret_cast<const trace_input *>(set + 8); }

// Runs one trace in fixed16. fixed16 is one int32_t, so the Q16.16 fields are read in place:
// copying them into fixed16 arrays first, GCC calls memcpy, which took a tenth of the time.
inline hull_trace<hop::fixed16> run(const hull<hop::fixed16> hs[4], const trace_input & t) {
	using S = hop::fixed16;
	static_assert(sizeof(S) == sizeof(int32_t), "fixed16 is its raw value");
	const S * a = reinterpret_cast<const S *>(t.start);
	const S * b = reinterpret_cast<const S *>(t.end);
	const S * half = reinterpret_cast<const S *>(t.half);
	const bool boxed = (t.half[0] | t.half[1] | t.half[2]) != 0;
	return boxed ? hull_sweep_box(hs[t.hull], a, b, t.blocking, half) : hull_sweep(hs[t.hull], a, b, t.blocking);
}

// FNV-1a over a result's fields, to compare the GBA's run with the PC's.
inline uint64_t hash_result(uint64_t h, const hull_trace<hop::fixed16> & r) {
	auto mix = [&](int32_t v) {
		for (int k = 0; k < 4; ++k) {
			h ^= static_cast<uint8_t>(v >> (8 * k));
			h *= 0x100000001b3ull;
		}
	};
	mix(r.fraction.raw);
	for (int i = 0; i < 3; ++i) {
		mix(r.endpos[i].raw);
		mix(r.normal[i].raw);
		mix(r.exit_normal[i].raw);
	}
	mix(r.exit_fraction.raw);
	mix(r.allsolid | r.hit << 1 | r.exited << 2);
	return h;
}

} // namespace hulls
