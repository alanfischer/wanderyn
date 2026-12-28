// fixed16's divide, square root and multiply in ARM code in IWRAM (fixed16_gba.s), for hop on
// the GBA. Include it before hop and point hop's hooks at it:
//
//   -include fixed16_gba.h -DHOP_FIXED16_DIV_RAW=gba_div16 -DHOP_FIXED16_SQRT_RAW=gba_sqrt16
//   -DHOP_FIXED16_MUL_RAW=gba_mul16 -DHOP_FIXED16_FUSED=gba_fused16   (Thumb code only)
//
// Each gives the same bits as hop's own code; gba_div16_self_test checks the divide, and
// gba_sqrt16_self_test the root. ARM code
// has smull and needs only the divide; Thumb code has no 32x32->64 multiply at all, so these
// give it smull through a call into IWRAM.
#pragma once
#include <stdint.h>

extern "C" int32_t gba_div16(int32_t a, int32_t b);

// hop-godot's hull walk, declared before it is defined only to keep it from being inlined: it runs
// from IWRAM (hull_walk.cpp).
namespace hopbsp {
template <typename S> struct hull;
template <typename S> struct hull_trace;
template <typename S> struct sweep_skin;
template <bool Clip, bool Boxed, typename S>
__attribute__((noinline)) bool recursive_hull_check_in(const hull<S> &, int, S, S, const S[3], const S[3], int,
                                                       hull_trace<S> &, const sweep_skin<S> &);
} // namespace hopbsp

// The quotients that don't fit in 32 bits, hop's way (the low 32 bits kept). Rare.
extern "C" int32_t gba_div16_slow(int32_t a, int32_t b);

// gba_div16 against hop's formula on edge cases and n pseudo-random pairs of every
// magnitude: returns how many differ.
int gba_div16_self_test(int n);

// floor(sqrt(raw * 2^16)): fixed16_sqrt_floor (fixed16_sqrt.h), bit for bit.
extern "C" int32_t gba_sqrt16(int32_t raw);

// gba_sqrt16 against fixed16_sqrt_floor on edge cases and n pseudo-random raws of every
// magnitude: returns how many differ.
int gba_sqrt16_self_test(int n);

extern "C" int32_t gba_mul16(int32_t a, int32_t b);
extern "C" int64_t gba_smull(int32_t a, int32_t b);

// hop's fused sums of products (hop/math/fused.h) with each product from smull.
struct gba_fused16 {
	using acc = uint64_t;
	static acc mul(int32_t a, int32_t b) { return static_cast<uint64_t>(gba_smull(a, b)); }
	static int32_t round(acc s) { return static_cast<int32_t>(static_cast<uint32_t>((s + 0x8000u) >> 16)); }
};
