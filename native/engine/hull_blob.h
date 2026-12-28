// Reading tools/convert_hulls.py's hull blob and the trace set tools/trace_check writes, for
// spike 0b. Both are read in place: from ROM on the GBA, from a file's bytes on the PC.
//
// The trace is hop-godot's own (src/hop_bsp_hull.h, on HOP_GODOT's include path), in fixed16:
// the code the game runs in double. The blob is laid out for it: planes are its fixed_plane,
// and every hull, hull 0 included, is a clipnode tree, hull 0's leaves written as their
// contents (tools/convert_hulls.py).
#pragma once
#include <stdint.h>
#include <string.h>

#include <hop_bsp_hull.h>

namespace hulls {

using F = hop::fixed16;

// The four hulls of a hull blob, in fixed16. Returns false on a blob that isn't one.
inline bool load_hulls(const uint8_t * blob, hopbsp::hull<F> out[4]) {
	int32_t h[16];
	memcpy(h, blob, sizeof h);
	if (memcmp(blob, "HUL1", 4) != 0)
		return false;
	static_assert(sizeof(hopbsp::fixed_plane) == 20 && sizeof(hopbsp::aligned_clipnode) == 8, "the blob's record sizes");
	for (int i = 0; i < 4; ++i) {
		out[i] = hopbsp::hull<F> {};
		out[i].planes = reinterpret_cast<const hopbsp::fixed_plane *>(blob + h[10]);
		out[i].node_count = h[2 + i];
		out[i].root = h[6 + i];
		out[i].clipnodes = reinterpret_cast<const hopbsp::aligned_clipnode *>(blob + h[11 + i]);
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
inline hopbsp::hull_trace<F> run(const hopbsp::hull<F> hs[4], const trace_input & t) {
	static_assert(sizeof(F) == sizeof(int32_t), "fixed16 is its raw value");
	const F * a = reinterpret_cast<const F *>(t.start);
	const F * b = reinterpret_cast<const F *>(t.end);
	const F * half = reinterpret_cast<const F *>(t.half);
	const bool boxed = (t.half[0] | t.half[1] | t.half[2]) != 0;
	return boxed ? hopbsp::hull_sweep_box(hs[t.hull], a, b, t.blocking, half, F {})
	             : hopbsp::hull_sweep(hs[t.hull], a, b, t.blocking);
}

// FNV-1a, a value's four bytes into h: the benches' hashes, to compare the GBA's run with the PC's.
inline void mix(uint64_t & h, int32_t v) {
	for (int k = 0; k < 4; ++k) {
		h ^= static_cast<uint8_t>(v >> (8 * k));
		h *= 0x100000001b3ull;
	}
}

// FNV-1a over a result's fields.
inline uint64_t hash_result(uint64_t h, const hopbsp::hull_trace<F> & r) {
	auto mix = [&](int32_t v) { hulls::mix(h, v); };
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
