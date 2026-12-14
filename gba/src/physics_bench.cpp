// Spike 0c: hop on the ARM7. demo_bounce's room (hop/examples/scenes.h, build_bounce) on hop's
// full simulator in fixed16: six static walls and seven moving bodies (a box, two capsules,
// an octahedron and three spheres) on springs and ropes. Then, for comparison, eight grenades
// in the same room (build_grenades), and the bounce scene on hop::lite, hop's small
// translation-only simulator (hop/examples/c64/bounce_scene.h).
//
// The same file builds for the GBA and for the PC. Each run ends in a hash of every body's
// state; fixed16 is integer arithmetic, so the two must agree bit for bit (make physics-bench
// checks). On the GBA each tick is also timed with the cycle counter, and the results go to
// mGBA's debug log, one HOP line per run and one HOP_CYCLES line with its timings:
//
//   HOP translate_50ms ticks 200 tick_ms 50 hash 0123456789abcdef
//   HOP_CYCLES translate_50ms mean 123456 median ... p90 ... worst ... cpu_pct_at_tick_rate ...
//
// "translate" clears every body's inertia, so nothing turns: the plan's "rotation off". The
// spike's exit is a 20 Hz tick with 8 bodies in at most 20% of the CPU: 167,772 cycles a tick.
#include <stdint.h>
#include <stdio.h>
#include <string.h>

#include <algorithm>

#include "c64/bounce_scene.h"
#include "scenes.h"

#if defined(__arm__)
#include "gba.h"
#endif
#if defined(HOP_FIXED16_DIV_RAW)
#include "fixed16_gba.h"
#endif

namespace {

using T = hop::fixed16;
using sim_t = hop::simulator<T>;

enum scene_kind { bounce, grenades, lite_bounce };

struct variant {
	const char * name;
	scene_kind scene;
	bool rotation;
	int tick_ms;
	int ticks;
	bool cheap = false; // the simulator settings a GBA game would trade for speed: see run
};

// 10 simulated seconds each. 50 ms is the 20 Hz tick the plan budgets for; 16 ms matches
// hop's Amiga bench (examples/amiga), for comparison.
constexpr variant variants[] = {
	{ "translate_50ms", bounce, false, 50, 200 },
	{ "translate_66ms", bounce, false, 66, 150 },
	{ "translate_100ms", bounce, false, 100, 100 },
	{ "translate_16ms", bounce, false, 16, 625 },
	{ "rotate_50ms", bounce, true, 50, 200 },
	{ "grenades_50ms", grenades, false, 50, 200 },
	{ "translate_50ms_cheap", bounce, false, 50, 200, true },
	{ "grenades_50ms_cheap", grenades, false, 50, 200, true },
	{ "lite_bounce_50ms", lite_bounce, false, 50, 200 },
	{ "lite_bounce_100ms", lite_bounce, false, 100, 100 },
};

// Closer to the game's load than the bounce scene: eight grenade-sized spheres (10 cm) thrown
// about the same room, bouncing off the walls and each other until they come to rest on the
// floor. No springs or ropes, and nothing turns.
scenes::scene<sim_t> build_grenades(sim_t & sim) {
	using tr = hop::scalar_traits<T>;
	scenes::scene<sim_t> sc;
	sim.set_gravity(scenes::v3<T>(0, 0, -9.81));
	const T one = tr::one();
	const T half = scenes::num<T>(0.5);
	scenes::add_static_box(sim, sc, scenes::v3<T>(3, 3, 0.5), scenes::v3<T>(0, 0, -0.5), half);
	scenes::add_static_box(sim, sc, scenes::v3<T>(3, 3, 0.5), scenes::v3<T>(0, 0, 6.5), half);
	scenes::add_static_box(sim, sc, scenes::v3<T>(0.5, 3, 3), scenes::v3<T>(-3.5, 0, 3), half);
	scenes::add_static_box(sim, sc, scenes::v3<T>(0.5, 3, 3), scenes::v3<T>(3.5, 0, 3), half);
	scenes::add_static_box(sim, sc, scenes::v3<T>(3, 0.5, 3), scenes::v3<T>(0, -3.5, 3), half);
	scenes::add_static_box(sim, sc, scenes::v3<T>(3, 0.5, 3), scenes::v3<T>(0, 3.5, 3), half);
	sc.first_dynamic = static_cast<int>(sc.bodies.size());
	for (int i = 0; i < 8; ++i) {
		auto s = std::make_shared<sim_t::solid_class>();
		s->set_mass(one);
		auto m = s->get_material();
		m.restitution = half;
		s->set_material(m);
		s->add_shape(std::make_shared<sim_t::shape_class>(hop::sphere<T>(scenes::num<T>(0.1))));
		s->set_inertia(hop::vec3<T> {});
		const double a = i * 0.785;
		s->set_position(scenes::v3<T>(-2 + 0.5 * i, 2.0 - 0.5 * i, 1 + 0.25 * i));
		s->set_velocity(scenes::v3<T>(6 * std::cos(a), 6 * std::sin(a), 3));
		sim.add_solid(s);
		sc.bodies.push_back(s);
	}
	return sc;
}

constexpr int max_ticks = 625;

#if defined(__arm__)
uint32_t tick_cycles[max_ticks] EWRAM_BSS;
uint32_t sorted[max_ticks] EWRAM_BSS;

void say(const char * s) { gba::log(s); }
#else
void say(const char * s) { printf("%s\n", s); }
#endif

// Runs the variant's ticks, timing each on the GBA.
template <typename Step> void tick(const variant & v, Step step) {
#if defined(__arm__)
	char mark[64];
	snprintf(mark, sizeof mark, "PROFILE START %s", v.name);
#if defined(PHYS_PROFILE_TICK)
	(void)mark; // profile that one tick alone
	for (int i = 0; i < v.ticks; ++i) {
		if (i == PHYS_PROFILE_TICK)
			say("PROFILE START tick");
		uint32_t t0 = gba::cycles();
		step();
		tick_cycles[i] = gba::cycles() - t0;
		if (i == PHYS_PROFILE_TICK)
			say("PROFILE STOP");
	}
#else
	say(mark); // for mgba_bench --profile; outside the timed ticks
	for (int i = 0; i < v.ticks; ++i) {
		uint32_t t0 = gba::cycles();
		step();
		tick_cycles[i] = gba::cycles() - t0;
	}
	say("PROFILE STOP");
#endif
#else
	for (int i = 0; i < v.ticks; ++i)
		step();
#endif
}

uint64_t run_lite(const variant & v) {
	auto s = std::make_unique<bounce::scene<T>>(); // a few KB: not on the stack
	bounce::build(*s);
	const T dt = hop::scalar_traits<T>::from_milli(v.tick_ms);
	tick(v, [&] { s->world.update(dt); });
	uint64_t h = scenes::fnv_basis;
	for (int i = 0; i < s->world.body_count(); ++i) {
		const auto p = s->world.get_position(static_cast<uint8_t>(i));
		const auto u = s->world.get_velocity(static_cast<uint8_t>(i));
		h = scenes::fnv(h, &p, sizeof p);
		h = scenes::fnv(h, &u, sizeof u);
	}
	return h;
}

uint64_t run(const variant & v) {
	if (v.scene == lite_bounce)
		return run_lite(v);
	sim_t sim;
#if defined(PHYS_TRY)
	{ // experiments with one setting, for every variant
		auto config = sim.get_config();
		PHYS_TRY;
		sim.set_config(config);
	}
#endif
	if (v.cheap) {
		// Euler rather than Heun (one evaluation a tick, not two), 4 contact solver sweeps
		// rather than 16, the plane-inflation narrowphase rather than GJK, and no spin at all.
		auto config = sim.get_config();
		config.integrator = hop::integrator_type::euler;
		config.solver_iterations = 4;
		config.accurate_narrowphase = false;
		config.angular_integration = false;
		sim.set_config(config);
	}
	auto sc = v.scene == bounce ? scenes::build_bounce(sim) : build_grenades(sim);
	if (!v.rotation)
		for (size_t i = sc.first_dynamic; i < sc.bodies.size(); ++i)
			sc.bodies[i]->set_inertia(hop::vec3<T> {});
	const T dt = hop::scalar_traits<T>::from_milli(v.tick_ms);
	tick(v, [&] { sim.update(dt); });
	uint64_t h = scenes::fnv_basis;
	for (auto & b : sc.bodies)
		h = scenes::hash_state(h, *b);
	return h;
}

void report(const variant & v, uint64_t hash) {
	char line[200];
	snprintf(line,
	         sizeof line,
	         "HOP %s ticks %d tick_ms %d hash %08lx%08lx",
	         v.name,
	         v.ticks,
	         v.tick_ms,
	         static_cast<unsigned long>(hash >> 32),
	         static_cast<unsigned long>(hash & 0xFFFFFFFFu));
	say(line);
#if defined(__arm__)
	uint64_t total = 0;
	for (int i = 0; i < v.ticks; ++i) {
		sorted[i] = tick_cycles[i];
		total += tick_cycles[i];
	}
#if defined(PHYS_TICK_LOG)
	// Every tick's cycles in thousands, 25 to a line.
	for (int i = 0; i < v.ticks; i += 25) {
		int n = snprintf(line, sizeof line, "TICKS %s %d:", v.name, i);
		for (int k = i; k < i + 25 && k < v.ticks; ++k)
			n += snprintf(line + n, sizeof line - n, " %lu", static_cast<unsigned long>(sorted[k] / 1000));
		say(line);
	}
#endif
	std::sort(sorted, sorted + v.ticks);
	const uint32_t mean = static_cast<uint32_t>(total / v.ticks);
	// The share of the CPU the physics takes at this tick rate, from the mean tick.
	const uint32_t ticks_per_second = 1000 / v.tick_ms;
	const uint32_t pct =
	    static_cast<uint32_t>((static_cast<uint64_t>(mean) * ticks_per_second * 100 + gba::cpu_hz / 2) / gba::cpu_hz);
	snprintf(line,
	         sizeof line,
	         "HOP_CYCLES %s mean %lu median %lu p90 %lu worst %lu cpu_pct_at_tick_rate %lu",
	         v.name,
	         static_cast<unsigned long>(mean),
	         static_cast<unsigned long>(sorted[v.ticks / 2]),
	         static_cast<unsigned long>(sorted[v.ticks * 9 / 10]),
	         static_cast<unsigned long>(sorted[v.ticks - 1]),
	         static_cast<unsigned long>(pct));
	say(line);
#endif
}

void run_all() {
	for (const variant & v : variants) {
#if defined(PHYS_ONLY)
		if (strcmp(v.name, PHYS_ONLY) != 0)
			continue; // -DPHYS_ONLY='"translate_50ms"' runs one variant
#endif
		report(v, run(v));
	}
}

} // namespace

#if defined(__arm__)
// The heap, for hop's vectors and shared pointers: EWRAM from the end of its static data.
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

// hop's scratch buffers are function statics (HOP_THREAD_LOCAL=static) whose destructors are
// registered against __dso_handle; newlib's exit wants _fini. Nothing exits on a cart.
extern "C" {
void * __dso_handle = nullptr;
void _fini() {}
}
#endif

extern "C" int main() {
#if defined(__arm__)
	gba::paint_stack();
	gba::set_cart_timing();
#if defined(CART_WAITCNT)
	REG_WAITCNT = CART_WAITCNT; // for trying other cart timings, as 0x431B: 2/1 wait states
#endif
	gba::start_log();
	gba::start_cycle_counter();
#endif
#if defined(HOP_FIXED16_DIV_RAW)
	{
		char line[80];
#if !defined(DIV16_TESTS)
#define DIV16_TESTS 20000
#endif
		const int bad = gba_div16_self_test(DIV16_TESTS);
		snprintf(line, sizeof line, "DIV16 self-test: %d of %d differ from hop's", bad, DIV16_TESTS + 18 * 18);
		say(line);
	}
#endif
#if defined(__arm__) && defined(HOP_FIXED16_SQRT_RAW)
	{
		char line[80];
		const int bad = gba_sqrt16_self_test(DIV16_TESTS);
		snprintf(line, sizeof line, "SQRT16 self-test: %d of %d differ from the exact root", bad,
		         DIV16_TESTS + 31 * 5 + 2);
		say(line);
	}
#endif
#if defined(PHYS_EWRAM_STACK)
	// hop's stack in EWRAM, as it would be beside the renderer, which leaves IWRAM ~4 KB.
	static uint32_t stack[4096] EWRAM_BSS;
	gba::gba_call_on_stack(run_all, stack + 4096);
	say("STACK in EWRAM");
#else
	run_all();
#endif
#if defined(__arm__)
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
#endif
	return 0;
}
