// Spike: hop's heightfield_traceable on the ARM7, against ground_trace.h's sweep.
//
// The island's ground, a crop of its seabed grid (the walk's surface), is built into a
// hop::heightfield_traceable<fixed16> on a static solid in a hop::simulator, in metres and
// Y up as the game has it. A player's box (32 x 72 x 32 units) is swept with
// simulator::trace_solid, the query the game's test_motion makes, along moves like a walk's:
// a tick's step across the ground and a short drop. The same moves go through
// ground_trace::sweep, the same box as its centre over the player's grid (hull 1's: the floor
// grown by its footprint, map units, Z up). Each is timed with the cycle
// counter; the log has the cycles, the heap and how often the two agree. -DHF_CAPSULE sweeps
// the game's player shape, a capsule, in place of the box.
//
//   HF_CYCLES hop_box mean ... median ... p90 ... worst ...
//   HF_CYCLES gba_hull ...
//   HF_AGREE ...
//   MEMORY heap ... stack ...
#include <stdint.h>
#include <stdio.h>
#include <string.h>

#include <algorithm>
#include <memory>
#include <vector>

#include <hop/hop.h>
#include <hop/traceables/heightfield_traceable.h>

#include "ground_trace.h"
#include "map.h"

#if defined(__arm__)
#include "gba.h"
#endif
#if defined(HOP_FIXED16_DIV_RAW)
#include "fixed16_gba.h"
#endif

#if defined(__arm__)
extern "C" const uint8_t map_blob[];
const uint8_t * blob_ptr = map_blob;
#else
const uint8_t * blob_ptr = nullptr;
#endif

namespace {

using T = hop::fixed16;
using V = hop::vec3<T>;
using sim_t = hop::simulator<T>;
using F = ground_trace::F;

#if defined(__arm__)
void say(const char * s) { gba::log(s); }
uint32_t now() { return gba::cycles(); }
#else
void say(const char * s) { printf("%s\n", s); }
uint32_t now() { return 0; }
#endif

#ifndef HF_CROP
#define HF_CROP 64 // grid points a side
#endif
constexpr int crop = HF_CROP;
constexpr int moves = 400;
constexpr double units_per_metre = 40.0;

V vec(double x, double y, double z) {
	V v;
	v.x = T::from_float(static_cast<float>(x));
	v.y = T::from_float(static_cast<float>(y));
	v.z = T::from_float(static_cast<float>(z));
	return v;
}

uint32_t seed = 12345;
uint32_t rnd() {
	seed = seed * 1664525u + 1013904223u;
	return seed >> 8;
}
int rnd_range(int lo, int hi) { return lo + static_cast<int>(rnd() % static_cast<uint32_t>(hi - lo + 1)); }

struct move {
	int32_t a[3], b[3]; // Q16 map units, the body's centre (z up)
};
move moves_[moves];
uint32_t hop_cycles_[moves], gba_cycles_[moves], sorted_[moves];
int32_t hop_frac_[moves], gba_frac_[moves];

void stats(const char * name, const uint32_t * c) {
	uint64_t total = 0;
	for (int i = 0; i < moves; ++i) {
		sorted_[i] = c[i];
		total += c[i];
	}
	std::sort(sorted_, sorted_ + moves);
	char line[160];
	snprintf(line,
	         sizeof line,
	         "HF_CYCLES %s mean %lu median %lu p90 %lu worst %lu",
	         name,
	         static_cast<unsigned long>(total / moves),
	         static_cast<unsigned long>(sorted_[moves / 2]),
	         static_cast<unsigned long>(sorted_[moves * 9 / 10]),
	         static_cast<unsigned long>(sorted_[moves - 1]));
	say(line);
}

void run() {
	const map::header * h = reinterpret_cast<const map::header *>(blob_ptr);
	const map::ground & g = *reinterpret_cast<const map::ground *>(blob_ptr + h->sec[map::sec_ground].offset);
	const double cell = g.cell / 65536.0; // map units
	// A crop over the island's west, round the walk's start: land, shore and some sea.
	const int c0 = 160, r0 = 230;
	std::vector<float> heights(crop * crop);
	for (int j = 0; j < crop; ++j)
		for (int i = 0; i < crop; ++i) {
			const double hu =
			    (g.floor_base + static_cast<double>(g.floor()[(r0 + j) * g.size + c0 + i]) * g.floor_step) / 65536.0;
			heights[j * crop + i] = static_cast<float>(hu / units_per_metre);
		}
	// Grid point (i, j) at map (x, y) = corner + (c0 + i + 0.5, r0 + j + 0.5) cells, as the
	// floor's samples sit at cell centres. hop's grid is centred on its origin.
	const double x0 = g.corner[0] / 65536.0 + (c0 + 0.5) * cell, y0 = g.corner[1] / 65536.0 + (r0 + 0.5) * cell;
	const double span = (crop - 1) * cell;
	const double cx = x0 + span / 2, cy = y0 + span / 2;

	sim_t sim;
	auto ground = std::make_shared<hop::solid<T>>();
	ground->set_infinite_mass();
	ground->set_coefficient_of_gravity(T {});
	auto field = std::make_unique<hop::heightfield_traceable<T>>();
	const double cm = cell / units_per_metre;
	field->build(crop, crop, heights.data(), vec(cm, 1, cm), V());
	ground->add_shape(std::make_shared<hop::shape<T>>(std::move(field)));
	// Map (x, y, z) is hop (x, z, y), in metres from the crop's centre.
	ground->set_position(vec(cx / units_per_metre, 0, cy / units_per_metre));
	sim.add_solid(ground);
	ground->set_collision_scope(1);
	ground->set_collide_with_scope(0);

	auto body = std::make_shared<hop::solid<T>>();
	hop::aa_box<T> box;
	box.mins = vec(-16 / units_per_metre, -36 / units_per_metre, -16 / units_per_metre);
	box.maxs = vec(16 / units_per_metre, 36 / units_per_metre, 16 / units_per_metre);
#if defined(HF_CAPSULE)
	// The game's player: a capsule 0.4 m in radius, 1.8 m tall (player.tscn), centred.
	const double r = 0.4, half = 0.9 - 0.4;
	body->add_shape(
	    std::make_shared<hop::shape<T>>(hop::capsule<T>(vec(0, -half, 0), vec(0, 2 * half, 0), T::from_float(r))));
#else
	body->add_shape(std::make_shared<hop::shape<T>>(box));
#endif
	body->set_mass(T::from_int(1));
	body->set_position(vec(cx / units_per_metre, 10, cy / units_per_metre));
	sim.add_solid(body);
	body->set_collision_scope(2);
	body->set_collide_with_scope(1);

	// Moves: a body standing on the ground (feet 0 to 2 units up), stepping up to 20 units
	// (a sprint's tick) and dropping 0 to 10; one in four is the ground check's 2-unit drop.
	const int32_t margin = static_cast<int32_t>(4 * cell * 65536);
	for (int k = 0; k < moves; ++k) {
		move & m = moves_[k];
		m.a[0] = static_cast<int32_t>(x0 * 65536) + margin +
		         static_cast<int32_t>(rnd() % static_cast<uint32_t>((span - 8 * cell) * 65536));
		m.a[1] = static_cast<int32_t>(y0 * 65536) + margin +
		         static_cast<int32_t>(rnd() % static_cast<uint32_t>((span - 8 * cell) * 65536));
		m.a[2] = ground_trace::height(ground_trace::field_of(g, 0), m.a[0], m.a[1]) + (36 << 16) + rnd_range(0, 2 << 16);
		if (k % 4 == 3) {
			m.b[0] = m.a[0];
			m.b[1] = m.a[1];
			m.b[2] = m.a[2] - (2 << 16);
		} else {
			m.b[0] = m.a[0] + rnd_range(-20 << 16, 20 << 16);
			m.b[1] = m.a[1] + rnd_range(-20 << 16, 20 << 16);
			m.b[2] = m.a[2] - rnd_range(0, 10 << 16);
		}
	}

	const hop::trace_query query { 1 };
	auto to_hop = [](const int32_t p[3]) { // map units to metres, z up to y up
		V v;
		v.x = T::from_raw(p[0] / 40);
		v.y = T::from_raw(p[2] / 40);
		v.z = T::from_raw(p[1] / 40);
		return v;
	};
#if !defined(HF_BURIED)
	// Each box first comes to rest on the ground, as a walking player stands: dropped from
	// 40 units up, untimed. Its move keeps the same offsets from there.
	for (int k = 0; k < moves; ++k) {
		move & m = moves_[k];
		hop::segment<T> drop;
		int32_t top[3] = { m.a[0], m.a[1], m.a[2] + (40 << 16) };
		drop.origin = to_hop(top);
		drop.direction = V();
		drop.direction.y = T::from_int(-2);
		body->set_position(drop.origin);
		hop::collision<T> col;
		sim.trace_solid(col, body.get(), drop, query);
		const int32_t rest = top[2] - static_cast<int32_t>((static_cast<int64_t>(col.time.raw) * (80 * 65536)) >> 16);
		const int32_t lift = rest + (1 << 14) - m.a[2]; // a quarter unit clear
		m.a[2] += lift;
		m.b[2] += lift;
	}
#endif
	for (int k = 0; k < moves; ++k) {
		const move & m = moves_[k];
		hop::segment<T> seg;
		seg.origin = to_hop(m.a);
		const V end = to_hop(m.b);
		hop::sub(seg.direction, end, seg.origin);
		body->set_position(seg.origin);
		hop::collision<T> col;
#if defined(HF_PROFILE) // mgba_bench --profile samples hop's sweeps alone
		say("PROFILE START hop");
#endif
		uint32_t t0 = now();
		sim.trace_solid(col, body.get(), seg, query);
		hop_cycles_[k] = now() - t0;
#if defined(HF_PROFILE)
		say("PROFILE STOP");
#endif
		hop_frac_[k] = col.time.raw;

		F a[3], b[3];
		for (int i = 0; i < 3; ++i) {
			a[i] = F::from_raw(m.a[i]);
			b[i] = F::from_raw(m.b[i]);
		}
		t0 = now();
		const hopbsp::hull_trace<F> tr = ground_trace::sweep(ground_trace::field_of(g, 1), a, b, 36 << 16);
		gba_cycles_[k] = now() - t0;
		gba_frac_[k] = tr.fraction.raw;
	}
	stats("hop_box", hop_cycles_);
	stats("gba_hull", gba_cycles_);
	int both_hit = 0, both_clear = 0, only_hop = 0, only_gba = 0;
	int64_t diff = 0;
	uint64_t hash = 0xcbf29ce484222325ull;
	for (int k = 0; k < moves; ++k) {
		const bool hh = hop_frac_[k] < 65536, gh = gba_frac_[k] < 65536;
		both_hit += hh && gh;
		both_clear += !hh && !gh;
		only_hop += hh && !gh;
		only_gba += !hh && gh;
		if (hh && gh)
			diff += hop_frac_[k] > gba_frac_[k] ? hop_frac_[k] - gba_frac_[k] : gba_frac_[k] - hop_frac_[k];
		hash = (hash ^ static_cast<uint32_t>(hop_frac_[k])) * 0x100000001b3ull;
	}
	char line[200];
	snprintf(line,
	         sizeof line,
	         "HF_AGREE both_hit %d both_clear %d only_hop %d only_gba %d mean_frac_diff_pct %d",
	         both_hit,
	         both_clear,
	         only_hop,
	         only_gba,
	         both_hit ? static_cast<int>(diff * 100 / both_hit / 65536) : 0);
	say(line);
	snprintf(line,
	         sizeof line,
	         "HF_HASH %08lx%08lx",
	         static_cast<unsigned long>(static_cast<uint32_t>(hash >> 32)),
	         static_cast<unsigned long>(static_cast<uint32_t>(hash)));
	say(line);
}

} // namespace

#if defined(__arm__)
extern "C" char end[];
static char * heap_top = end;
static char * heap_high = end;
extern "C" void * _sbrk(int incr) {
	constexpr uintptr_t ewram_end = 0x02040000;
	char * prev = heap_top;
	if (reinterpret_cast<uintptr_t>(heap_top + incr) > ewram_end)
		return reinterpret_cast<void *>(-1);
	heap_top += incr;
	if (heap_top > heap_high)
		heap_high = heap_top;
	return prev;
}
extern "C" {
void * __dso_handle = nullptr;
void _fini() {}
}
#endif

#if defined(__arm__)
extern "C" int main() {
	gba::paint_stack();
	gba::set_cart_timing();
	gba::start_log();
	gba::start_cycle_counter();
	run();
	char line[120];
	snprintf(line,
	         sizeof line,
	         "MEMORY heap %lu bytes, stack %lu of %lu",
	         static_cast<unsigned long>(heap_high - end),
	         static_cast<unsigned long>(gba::stack_used()),
	         static_cast<unsigned long>(gba::stack_size()));
	say(line);
	say("BENCH DONE");
	for (;;) {
	}
}
#else
#include <fstream>
#include <iterator>
int main(int argc, char ** argv) {
	if (argc < 2)
		return 1;
	std::ifstream f(argv[1], std::ios::binary);
	static std::vector<uint8_t> blob((std::istreambuf_iterator<char>(f)), std::istreambuf_iterator<char>());
	blob_ptr = blob.data();
	run();
	return 0;
}
#endif
