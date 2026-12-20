// hop::lite in the level: lite_world.h's traceable (the BSP's hulls and the island's ground)
// in a hop::lite world, on the GBA, timed and checked bit for bit against the PC.
//
// Bodies about each of the map's cameras: ten bodies thrown from a metre or two up, four
// creatures (the game's 0.6 x 1.5 m capsule: hull 0, expanded by its box), four bolts (0.05 m
// spheres: hull 0) and two crates (0.8 m cubes: hull 3), and the player, walking the walk's
// script from the camera, its pmove traced through the world. Every second one of the ten is
// dropped on the player from 2 m above it, or from under the ceiling. Ten seconds of 20 Hz
// ticks each. The log has each run's tick cycles (the player and the bodies), the player's
// alone, what the bodies hit, how often they hit the player and stopped it, how many rest on the
// island's ground, how many ended in the level's solid or under its ground (none, if it holds),
// and a hash of every tick's positions and velocities:
//
//   LITE_RUN camera 0 bodies 11 hits level ... body ... player ... blocked ... on_ground ... lost ...
//   LITE_CYCLES ticks ... mean ... median ... p90 ... worst ... cpu_pct_at_tick_rate ...
//   LITE_PLAYER_CYCLES ...
//   LITE_HASH ... lost ...
//   MEMORY ...
//
// They start where the dice put them, some of them in a pillar: a stress, which a game's
// spawns are not. -DLITE_VERBOSE (on the PC) prints where each body ends; -DLITE_PROFILE
// marks the bodies' ticks for mgba_bench --profile. (The player walking the level alone is the
// walk bench's: walk_main.cpp.)
#include <stdint.h>
#include <stdio.h>
#include <string.h>

#include <algorithm>
#include <new>

#include "hull_blob.h"
#include "lite_world.h"
#include "map.h"
#include "walk_script.h"

#include <pmove_lite.h>

#if defined(__arm__)
#include "gba.h"

// A function static's destructor is registered against __dso_handle (declared here first, so
// with C linkage); newlib's exit wants _fini. Nothing exits on a cart.
extern "C" {
void * __dso_handle = nullptr;
void _fini() {}
}
extern "C" const uint8_t map_blob[], hull_blob[];
const uint8_t * blob_ptr = map_blob;
const uint8_t * hull_ptr = hull_blob;
#else
const uint8_t * blob_ptr = nullptr;
const uint8_t * hull_ptr = nullptr;
#endif

namespace {

using F = lite_world::F;
using V = lite_world::vec;
using world_t = hop::lite::world<F, 16, 8, true>;
using rounded_box = hop::rounded_box<F>;
using player_world = pmove_lite::world<world_t, lite_world::level>;

#if defined(__arm__)
void say(const char * s) { gba::log(s); }
uint32_t now() { return gba::cycles(); }
#else
void say(const char * s) { printf("%s\n", s); }
uint32_t now() { return 0; }
#endif

constexpr int ticks = 200; // ten seconds at 20 Hz
constexpr int max_runs = 4;
constexpr uint32_t tick_period = 16777216 / 20;
constexpr int sample_capacity = ticks * max_runs;

hopbsp::hull<F> hulls_[4];
uint32_t cycles_[sample_capacity];
uint32_t player_cycles_[sample_capacity];
world_t world_;
uint64_t hash_ = 0xcbf29ce484222325ull;
constexpr pmove::config config_ = walk_script::player_config();

struct counts {
	int map = 0, body = 0; // map: the level, the BSP or the ground
	int player = 0; // bodies that hit the player
} hits_;
uint8_t player_body_ = world_t::none;

void on_hit(void *, uint8_t, uint8_t b, F, const V &) {
	if (b == world_t::traceable_hit)
		++hits_.map;
	else if (b == player_body_)
		++hits_.player;
	else
		++hits_.body;
}

void mix(int32_t v) { hulls::mix(hash_, v); }

// A small deterministic stream, the same on both.
uint32_t seed_ = 12345;
int32_t next(int32_t range) { // in [-range, range)
	seed_ = seed_ * 1103515245u + 12345u;
	return static_cast<int32_t>((seed_ >> 8) % static_cast<uint32_t>(2 * range)) - range;
}

// A point (map units) in the level's solid, or under its ground.
bool lost_at(const F u[3], const map::ground * g) {
	const bool solid = hopbsp::hull_point_contents(hulls_[0], hulls_[0].root, u) == hop_bsp::CONTENTS_SOLID;
	const bool under = g && u[2].raw < ground_trace::height(ground_trace::field_of(*g, 0), u[0].raw, u[1].raw);
	return solid || under;
}

void fresh_world(lite_world::level & lvl) {
	world_.~world_t();
	new (&world_) world_t();
	world_.set_traceable(&lvl);
	world_.set_hit_callback(on_hit, nullptr);
	world_.set_restitution(world_t::traceable_hit, F::from_raw(16384)); // the level's: 0.25
	player_body_ = world_t::none;
}

void stats(const char * name, const uint32_t * c, int n) {
	static uint32_t sorted[sample_capacity];
	memcpy(sorted, c, n * sizeof *c);
	std::sort(sorted, sorted + n);
	uint64_t sum = 0;
	for (int i = 0; i < n; ++i)
		sum += sorted[i];
	const uint32_t mean = static_cast<uint32_t>(sum / n);
	char line[200];
	snprintf(line,
	         sizeof line,
	         "%s ticks %d mean %lu median %lu p90 %lu worst %lu cpu_pct_at_tick_rate %lu",
	         name,
	         n,
	         static_cast<unsigned long>(mean),
	         static_cast<unsigned long>(sorted[n / 2]),
	         static_cast<unsigned long>(sorted[n * 9 / 10]),
	         static_cast<unsigned long>(sorted[n - 1]),
	         static_cast<unsigned long>(mean * 100 / tick_period));
	say(line);
}

int run(int cam, const map::camera & c, lite_world::level & lvl, const map::ground * g) {
	fresh_world(lvl);
	const F eye[3] = { F::from_raw(c.pos[0]), F::from_raw(c.pos[1]), F::from_raw(c.pos[2]) };
	const V at = lite_world::to_metres(eye);
	auto place = [&](const rounded_box & shape, F mass, F up, F bounce) {
		// Within 1.5 m of the camera across, `up` above its eye, thrown at up to 3 m/s.
		// One draw a statement: the order a call's arguments are worked out in is the compiler's.
		const int32_t px = next(98304), py = next(98304);
		const int32_t vx = next(196608), vy = next(196608), vz = next(65536);
		const uint8_t i = world_.add_body(shape, V(at.x + F::from_raw(px), at.y + F::from_raw(py), at.z + up), mass);
		world_.set_restitution(i, bounce);
		world_.set_velocity(i, V(F::from_raw(vx), F::from_raw(vy), F::from_raw(vz)));
	};
	const rounded_box creature = rounded_box::capsule(2, F::from_raw(29491), F::from_raw(19661)); // 0.45, 0.3
	const rounded_box bolt = rounded_box::sphere(F::from_raw(3277)); // 0.05
	const rounded_box crate = rounded_box::box(V(F::from_raw(26214), F::from_raw(26214), F::from_raw(26214))); // 0.4
	for (int k = 0; k < 4; ++k)
		place(creature, F::from_int(40), F::from_int(1), F {});
	for (int k = 0; k < 4; ++k)
		place(bolt, F::from_raw(6554), F::from_int(1), F::from_raw(19661));
	for (int k = 0; k < 2; ++k)
		place(crate, F::from_int(20), F::from_int(2), F::from_raw(13107));
	const int thrown = world_.body_count();
	// The player, at the camera, walking the walk's script; its body last.
	const walk_script::start_pose pose { { c.pos[0], c.pos[1], c.pos[2] }, c.yaw };
	walk_script::walk_state w = walk_script::start_at(pose, g);
	player_world pw;
	pw.lite = &world_;
	pw.level = &lvl;
	player_body_ = pw.add(w.player);
	const int bodies = world_.body_count();

	hits_ = counts {};
	lvl.traces = 0;
	const F dt = F::from_raw(3277); // 0.05 s
	uint32_t * cyc = cycles_ + cam * ticks;
	uint32_t * pcyc = player_cycles_ + cam * ticks;
	for (int t = 0; t < ticks; ++t) {
		if (t % 20 == 10) { // one of the ten, dropped from up to 2 m above the player, moving with it
			const uint8_t k = static_cast<uint8_t>((t / 20) % thrown);
			const V p = world_.get_position(pw.self), v = world_.get_velocity(pw.self);
			// Under the ceiling, if it is lower: a body put in the level's solid has no way out.
			hop::lite::trace_hit<F> up;
			hop::segment<F> rise;
			rise.set_start_dir(p, V(F {}, F {}, F::from_int(2)));
			lvl.trace_solid(up, world_.get_shape(k), rise);
			const F h = up.hit ? F::from_int(2) * up.time - F::from_raw(3277) : F::from_int(2); // 0.05 m clear
			if (h > F {}) {
				world_.set_position(k, V(p.x, p.y, p.z + h));
				world_.set_velocity(k, V(v.x, v.y, -F::from_int(1)));
			}
		}
		const pmove::command cmd = w.bot.step(w.player);
#if defined(LITE_PROFILE) // mgba_bench --profile samples the ticks alone
		say("PROFILE START lite");
#endif
		const uint32_t t0 = now();
		pmove::tick(w.player, cmd, pw, config_);
		pw.place(w.player);
		const uint32_t t1 = now();
		world_.update(dt);
		cyc[t] = now() - t0;
		pcyc[t] = t1 - t0;
#if defined(LITE_PROFILE)
		say("PROFILE STOP");
#endif
		for (int i = 0; i < bodies; ++i) {
			const V p = world_.get_position(i), v = world_.get_velocity(i);
			mix(p.x.raw), mix(p.y.raw), mix(p.z.raw), mix(v.x.raw), mix(v.y.raw), mix(v.z.raw);
		}
		hash_ = walk_script::hash_player(hash_, w.player);
	}
	// Lost: a body whose centre is in the level's solid, or under its ground.
	int lost = 0, on_ground = 0;
	for (int i = 0; i < bodies; ++i) {
		const V p = world_.get_position(i);
		const F u[3] = { lite_world::to_units(p.x), lite_world::to_units(p.y), lite_world::to_units(p.z) };
		lost += lost_at(u, g);
		// Which of the level's two it rests on, by a trace down past its feet: its box's
		// depth, and 0.1 m.
		const F depth = world_.get_shape(i).half.z + world_.get_shape(i).radius;
		hop::lite::trace_hit<F> hit;
		hop::segment<F> down;
		down.set_start_dir(p, V(F {}, F {}, -(depth + F::from_raw(6554))));
		if (world_.trace_segment(hit, down, static_cast<uint8_t>(i)) == world_t::traceable_hit &&
		    hit.user_id == lite_world::level::hit_ground)
			++on_ground;
#if defined(LITE_VERBOSE)
		const V v = world_.get_velocity(i);
		printf("  body %d at %.1f %.1f %.1f units, ground %.1f, speed %.3f %.3f %.3f m/s\n", i, u[0].raw / 65536.0,
		       u[1].raw / 65536.0, u[2].raw / 65536.0, g ? ground_trace::height(ground_trace::field_of(*g, 0), u[0].raw, u[1].raw) / 65536.0 : 0.0,
		       v.x.raw / 65536.0, v.y.raw / 65536.0, v.z.raw / 65536.0);
#endif
	}
	char line[200];
	snprintf(line,
	         sizeof line,
	         "LITE_RUN camera %d bodies %d hits level %d body %d player %d blocked %d on_ground %d lost %d traces %d",
	         cam,
	         bodies,
	         hits_.map,
	         hits_.body,
	         hits_.player,
	         pw.body_hits,
	         on_ground,
	         lost,
	         lvl.traces);
	say(line);
	return lost;
}

void run_all() {
	if (!hulls::load_hulls(hull_ptr, hulls_)) {
		say("LITE no hull blob");
		return;
	}
	map::header h;
	memcpy(&h, blob_ptr, sizeof h);
	const map::ground * g = map::ground_of(blob_ptr);
	F mins[3], maxs[3];
	lite_world::bound_of(blob_ptr, g, mins, maxs);
	static lite_world::level lvl(hulls_, g, mins, maxs);
	const int cams = std::min<int>(max_runs, h.sec[map::sec_cameras].count);
	int lost = 0;
	for (int k = 0; k < cams; ++k) {
		map::camera c;
		memcpy(&c, blob_ptr + h.sec[map::sec_cameras].offset + k * sizeof c, sizeof c);
		lost += run(k, c, lvl, g);
	}
	stats("LITE_CYCLES", cycles_, cams * ticks);
	stats("LITE_PLAYER_CYCLES", player_cycles_, cams * ticks);
	char line[120];
	snprintf(line,
	         sizeof line,
	         "LITE_HASH %08lx%08lx lost %d",
	         static_cast<unsigned long>(static_cast<uint32_t>(hash_ >> 32)),
	         static_cast<unsigned long>(static_cast<uint32_t>(hash_)),
	         lost);
	say(line);
}

} // namespace

#if defined(__arm__)
extern "C" int main() {
	gba::paint_stack();
	gba::set_cart_timing();
	gba::start_log();
	gba::start_cycle_counter();
	run_all();
	char line[120];
	snprintf(line,
	         sizeof line,
	         "MEMORY world %lu bytes, level %lu, stack %lu of %lu",
	         static_cast<unsigned long>(sizeof(world_t)),
	         static_cast<unsigned long>(sizeof(lite_world::level)),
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
#include <vector>
int main(int argc, char ** argv) {
	if (argc < 3)
		return 1;
	std::ifstream f(argv[1], std::ios::binary), fh(argv[2], std::ios::binary);
	static std::vector<uint8_t> blob((std::istreambuf_iterator<char>(f)), std::istreambuf_iterator<char>());
	static std::vector<uint8_t> hull((std::istreambuf_iterator<char>(fh)), std::istreambuf_iterator<char>());
	blob_ptr = blob.data();
	hull_ptr = hull.data();
	run_all();
	return 0;
}
#endif
