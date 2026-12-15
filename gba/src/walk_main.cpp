// Walking the cathedral: the renderer (spike 0a), the hull trace (0b) and a player moving
// through it (pmove-godot's fixed/pmove.h), in one frame, as a game would run them. The player's
// traces go through hop: a hop::lite world (pmove_lite.h) whose traceable is the level
// (lite_world.h), with the player's body its only one.
//
// A scripted player (walk_script.h) wanders the map from the player start. On the GBA, at boot:
//
//   1. The ticks back to back, each timed, with the traces it made. Ends in a hash of the
//      player after every tick; `walk_host` runs the same ticks on the PC, and `make
//      walk-bench` checks the two hashes agree.
//   2. The script again in real time, once per view: ticks at 20 Hz on the GBA's own clock,
//      and a frame drawn between them as fast as it goes, the camera between the last two
//      ticks. Frames are timed flip to flip, so they include the wait for the vertical blank.
//
// Then it is the player's:
//
//   D-pad up/down     forward / back          L / R          strafe
//   D-pad left/right  turn                    A              jump
//   Select + up/down  look up / down          B (held)       walk, not run
//   Select + L / R    change the view         Start          rerun the benchmark
#include <stdint.h>
#include <stdio.h>
#include <string.h>

#include <new>

#include "hud.h"
#include "hull_blob.h"
#include "lite_world.h"
#include "walk_script.h"

#include <pmove.h>
#include <pmove_lite.h>

#if defined(__arm__)
#include "gba.h"
#include "render.h"
#include "screen.h"
extern "C" const uint8_t map_blob[], hull_blob[];

// Nothing is freed on the cart. The level's vtable names its deleting destructor, and
// libstdc++'s operator delete would bring newlib's malloc, and its data, into IWRAM.
void operator delete(void *) noexcept {}
void operator delete(void *, unsigned) noexcept {}
#else
#include <vector>

#include "map.h"
#define EWRAM_BSS
#endif

namespace {

using F = pmove::F;

// The map blob's ground, on the island; none elsewhere. Set once the blob is in hand.
const map::ground * ground_ = nullptr;

constexpr int bench_ticks = 1200; // a minute of play
constexpr int replay_ticks = 600; // half a minute, per view

using walk_script::start_pose;
using walk_script::walk_state;

walk_state start_at(const start_pose & s) { return walk_script::start_at(s, ground_); }

hopbsp::hull<F> hulls_[4] EWRAM_BSS; // read once a trace: IWRAM is the renderer's
constexpr pmove::config config_ = walk_script::player_config();

// The level as hop sees it, set once the blobs are in hand, and the lite world the player walks
// in: the level, and the player's body. Built in place: as globals, their destructors would be
// registered to run at exit, which brings newlib's atexit into IWRAM, and nothing exits on a cart.
using lite_t = hop::lite::world<F, 1, 1, true>;
using player_world = pmove_lite::world<lite_t, lite_world::level>;
alignas(lite_world::level) uint8_t level_mem_[sizeof(lite_world::level)] EWRAM_BSS;
alignas(lite_t) uint8_t lite_mem_[sizeof(lite_t)] EWRAM_BSS;
lite_world::level * level_ EWRAM_BSS;
lite_t * lite_ EWRAM_BSS;

void set_level(const uint8_t * blob) {
	F mins[3], maxs[3];
	lite_world::bound_of(blob, ground_, mins, maxs);
	level_ = new (level_mem_) lite_world::level(hulls_, ground_, mins, maxs);
}

// pmove's world, fresh, with the player's body where p is.
player_world world_for(const pmove::player & p) {
	lite_ = new (lite_mem_) lite_t();
	lite_->set_traceable(level_);
	player_world w;
	w.lite = lite_;
	w.level = level_;
	w.add(p);
	return w;
}

// One tick of the player, and its body after it.
void tick(walk_state & w, const pmove::command & c, player_world & world) {
	pmove::tick(w.player, c, world, config_);
	world.place(w.player);
}

uint32_t tick_cycles_[bench_ticks] EWRAM_BSS;
uint32_t tick_traces_[bench_ticks] EWRAM_BSS;
uint32_t sorted_[bench_ticks] EWRAM_BSS;

uint32_t percentile(const uint32_t * v, int n, int pct) {
	memcpy(sorted_, v, n * sizeof *v);
	for (int i = 1; i < n; ++i) // insertion sort: small, and it runs once
		for (int j = i; j > 0 && sorted_[j - 1] > sorted_[j]; --j) {
			uint32_t t = sorted_[j];
			sorted_[j] = sorted_[j - 1];
			sorted_[j - 1] = t;
		}
	int k = (n - 1) * pct / 100;
	return sorted_[k];
}

#if defined(__arm__)
using gba::cycles;
void say(const char * s) { gba::log(s); }
#else
uint32_t cycles() { return 0; }
void say(const char * s) { printf("%s\n", s); }
#endif

// A log line, built with the HUD's number formatting: printf's would bring newlib's data into
// IWRAM, and there is no room.
struct line_out {
	char text[200];
	char * end = text;
	line_out & s(const char * t) {
		end = hud::cat(end, t);
		return *this;
	}
	line_out & u(uint32_t v) {
		char n[12];
		return s(hud::utoa(v, n));
	}
	line_out & i(int32_t v) {
		if (v < 0)
			s("-");
		return u(v < 0 ? 0u - static_cast<uint32_t>(v) : static_cast<uint32_t>(v));
	}
	line_out & hex(uint64_t v) {
		for (int k = 60; k >= 0; k -= 4)
			*end++ = "0123456789abcdef"[(v >> k) & 15];
		*end = 0;
		return *this;
	}
	void out() const { say(text); }
};

// Phase 1: the ticks back to back. Returns the hash of the player after each.
uint64_t run_ticks(const start_pose & s, bool report) {
	walk_state w = start_at(s);
	player_world world = world_for(w.player);
	uint64_t h = 0xcbf29ce484222325ull;
	uint32_t walking = 0, swimming = 0;
	for (int t = 0; t < bench_ticks; ++t) {
		const pmove::command c = w.bot.step(w.player);
		const int traces_before = world.traces;
		const uint32_t t0 = cycles();
		tick(w, c, world);
		tick_cycles_[t] = cycles() - t0;
		tick_traces_[t] = static_cast<uint32_t>(world.traces - traces_before);
		h = walk_script::hash_player(h, w.player);
		walking += w.player.on_ground;
		swimming += w.player.in_water;
		if (report && t % 100 == 99) {
			line_out()
			    .s("WALK_AT tick ")
			    .u(t + 1)
			    .s(" pos ")
			    .i(w.player.origin[0].raw >> 16)
			    .s(" ")
			    .i(w.player.origin[1].raw >> 16)
			    .s(" ")
			    .i(w.player.origin[2].raw >> 16)
			    .s(" ground ")
			    .u(w.player.on_ground)
			    .s(" water ")
			    .u(w.player.in_water)
			    .out();
		}
	}
	if (report) {
		uint64_t total = 0, traces = 0;
		for (int t = 0; t < bench_ticks; ++t) {
			total += tick_cycles_[t];
			traces += tick_traces_[t];
		}
		line_out()
		    .s("WALK_TICK count ")
		    .u(bench_ticks)
		    .s(" mean ")
		    .u(static_cast<uint32_t>(total / bench_ticks))
		    .s(" median ")
		    .u(percentile(tick_cycles_, bench_ticks, 50))
		    .s(" p90 ")
		    .u(percentile(tick_cycles_, bench_ticks, 90))
		    .s(" worst ")
		    .u(percentile(tick_cycles_, bench_ticks, 100))
		    .out();
		line_out()
		    .s("WALK_TRACES per_tick_x100 ")
		    .u(static_cast<uint32_t>(traces * 100 / bench_ticks))
		    .s(" median ")
		    .u(percentile(tick_traces_, bench_ticks, 50))
		    .s(" p90 ")
		    .u(percentile(tick_traces_, bench_ticks, 90))
		    .s(" worst ")
		    .u(percentile(tick_traces_, bench_ticks, 100))
		    .s(" cycles_per_trace ")
		    .u(static_cast<uint32_t>(traces ? total / traces : 0))
		    .s(" sunk ")
		    .u(world.sunk)
		    .out();
		line_out()
		    .s("WALK_STATES ticks_on_ground ")
		    .u(walking)
		    .s(" in_water ")
		    .u(swimming)
		    .s(" in_air ")
		    .u(bench_ticks - walking - swimming)
		    .out();
		line_out().s("WALK_HASH ").hex(h).out();
	}
	return h;
}

} // namespace

#if defined(__arm__)

namespace {

using namespace screen;
// Textures copied out of ROM, if they fit (the cathedral's take 72 KB; ww_chasm's 180 KB stay in ROM,
// which costs a frame about 2%).
uint8_t tex_ram[80 * 1024] EWRAM_BSS;
char line[220] EWRAM_BSS;
char num[16] EWRAM_BSS;
int view = 2;

constexpr uint32_t tick_period = gba::cpu_hz / 20;
constexpr int max_ticks_per_frame = 3;
constexpr int max_frames = 4096;
uint32_t frame_period_[max_frames] EWRAM_BSS;

// The camera between the last two ticks: a of the way from p to q, Q16.
renderer::camera camera_between(const pmove::player & p, const pmove::player & q, int32_t a, int yaw, int pitch) {
	renderer::camera c;
	for (int i = 0; i < 3; ++i) {
		const int32_t d = q.origin[i].raw - p.origin[i].raw;
		c.pos[i] = p.origin[i].raw + static_cast<int32_t>((static_cast<int64_t>(d) * a) >> 16);
	}
	c.pos[2] += pmove::eye_above_origin << 16;
	c.yaw = yaw & 1023;
	c.pitch = pitch;
	return c;
}

int32_t fraction_of_tick(uint32_t acc) {
	return static_cast<int32_t>((static_cast<uint64_t>(acc) << 16) / tick_period);
}

// Phase 2, for one view: the script in real time.
void replay(const start_pose & s, int v) {
	set_view(v);
	walk_state w = start_at(s);
	pmove::player prev = w.player;
	player_world world = world_for(w.player);
	uint64_t tick_total = 0, render_total = 0, ground_total = 0;
	int ticks = 0, frames = 0, dropped = 0, shots = 0;
	uint32_t acc = 0, last = cycles();
	flip(); // start on a vertical blank, like every frame after
	uint32_t frame_start = cycles();
	last = frame_start;
	while (ticks < replay_ticks && frames < max_frames) {
		uint32_t now = cycles();
		acc += now - last;
		last = now;
		const uint32_t t0 = cycles();
		int ran = 0;
		while (acc >= tick_period && ticks < replay_ticks) {
			if (ran == max_ticks_per_frame) { // too far behind: let game time slip
				dropped += acc / tick_period;
				acc %= tick_period;
				break;
			}
			prev = w.player;
			const pmove::command c = w.bot.step(w.player);
			tick(w, c, world);
			acc -= tick_period;
			++ticks;
			++ran;
		}
		const uint32_t t1 = cycles();
		renderer::render(camera_between(prev, w.player, fraction_of_tick(acc), w.bot.yaw, 0), back());
		const uint32_t t2 = cycles();
		tick_total += t1 - t0;
		render_total += t2 - t1;
		ground_total += renderer::stats.ground_cycles;
		if (v == 2 && ticks >= (shots + 1) * replay_ticks / 4 && shots < 4) {
			++shots;
			char * p = hud::cat(line, "SHOW ");
			hud::cat(p, hud::utoa(100 + shots, num));
			say(line);
		}
		flip();
		const uint32_t end = cycles();
		frame_period_[frames++] = end - frame_start;
		frame_start = end;
	}
	// A frame at 15 fps or more is one shown within four vertical blanks.
	const uint32_t blanks4 = 4 * 280896 + 280896 / 2;
	int at15 = 0;
	uint64_t total = 0;
	for (int i = 0; i < frames; ++i) {
		total += frame_period_[i];
		at15 += frame_period_[i] <= blanks4;
	}
	const uint32_t median = percentile(frame_period_, frames, 50);
	const uint32_t slow10 = percentile(frame_period_, frames, 90);
	char * p = hud::cat(line, "WALK_VIEW ");
	p = hud::cat(p, views[v].name);
	p = hud::cat(p, " frames ");
	p = hud::cat(p, hud::utoa(frames, num));
	p = hud::cat(p, " median_fps ");
	p = hud::cat(p, fps_text(median, num));
	p = hud::cat(p, " p90_fps ");
	p = hud::cat(p, fps_text(slow10, num));
	p = hud::cat(p, " mean_fps ");
	p = hud::cat(p, fps_text(static_cast<uint32_t>(total / frames), num));
	p = hud::cat(p, " frames_at_15fps_pct ");
	p = hud::cat(p, hud::utoa(at15 * 100 / frames, num));
	p = hud::cat(p, " tick_cycles_per_frame ");
	p = hud::cat(p, hud::utoa(static_cast<uint32_t>(tick_total / frames), num));
	p = hud::cat(p, " render_cycles_per_frame ");
	p = hud::cat(p, hud::utoa(static_cast<uint32_t>(render_total / frames), num));
	if (ground_) {
		p = hud::cat(p, " ground_cycles_per_frame ");
		p = hud::cat(p, hud::utoa(static_cast<uint32_t>(ground_total / frames), num));
	}
	p = hud::cat(p, " ticks_dropped ");
	hud::cat(p, hud::utoa(dropped, num));
	say(line);
}

void bench(const start_pose & s) {
	run_ticks(s, true);
	for (int v = 0; v < num_views; ++v)
		replay(s, v);
	char * p = hud::cat(line, "STACK used ");
	p = hud::cat(p, hud::utoa(gba::stack_used(), num));
	p = hud::cat(p, " of ");
	hud::cat(p, hud::utoa(gba::stack_size(), num));
	say(line);
	say("BENCH DONE");
}

void wait_release() {
	while (keys()) {
	}
}

} // namespace

extern "C" int main();

int main() {
	gba::paint_stack();
	gba::set_cart_timing();
	gba::start_log();
	gba::start_cycle_counter();
	renderer::clock = [] { return gba::cycles(); };

	if (!renderer::init(map_blob, tex_ram, sizeof(tex_ram)) || !hulls::load_hulls(hull_blob, hulls_)) {
		say("map or hull blob rejected");
		for (;;) {
		}
	}
	const uint16_t * pal = renderer::palette();
	for (int i = 0; i < 256; i++)
		PALETTE[i] = pal[i];
	REG_DISPCNT = 4 | 0x400;

	ground_ = map::ground_of(map_blob);
	set_level(map_blob);
	const start_pose start = walk_script::start_of(map_blob);
	bench(start);

	// Play.
	set_view(view);
	walk_state w = start_at(start);
	pmove::player prev = w.player;
	player_world world = world_for(w.player);
	int yaw8 = w.bot.yaw << 8, pitch8 = 0;
	uint32_t acc = 0, last = cycles(), frame_mark = last, frame_cycles = tick_period, tick_cycles = 0;
	int traces = 0;
	for (;;) {
		uint16_t k = keys();
		if (k & key_start) {
			wait_release();
			bench(start);
			set_view(view);
			w = start_at(start);
			world = world_for(w.player);
			prev = w.player;
			last = cycles();
			acc = 0;
			continue;
		}
		if ((k & key_select) && (k & (key_l | key_r))) {
			view = (view + (k & key_r ? 1 : num_views - 1)) % num_views;
			set_view(view);
			while (keys() & (key_l | key_r)) {
			}
			k &= ~(key_l | key_r);
		}
		uint32_t now = cycles();
		const uint32_t dt = now - last;
		acc += dt;
		last = now;
		const int32_t turn = static_cast<int32_t>((dt > gba::cpu_hz / 4 ? gba::cpu_hz / 4 : dt) >> 7);
		if (k & key_select) {
			if (k & key_up)
				pitch8 += turn / 2;
			if (k & key_down)
				pitch8 -= turn / 2;
			if (pitch8 > (200 << 8))
				pitch8 = 200 << 8;
			if (pitch8 < -(200 << 8))
				pitch8 = -(200 << 8);
		} else {
			if (k & key_left)
				yaw8 += turn;
			if (k & key_right)
				yaw8 -= turn;
		}
		const int forward = (k & key_select) ? 0 : ((k & key_up) ? 1 : 0) - ((k & key_down) ? 1 : 0);
		const int side = ((k & key_r) ? 1 : 0) - ((k & key_l) ? 1 : 0);
		const uint32_t t0 = cycles();
		int ran = 0;
		while (acc >= tick_period) {
			if (ran == max_ticks_per_frame) {
				acc %= tick_period;
				break;
			}
			prev = w.player;
			const int before = world.traces;
			tick(w, walk_script::make_command(yaw8 >> 8, forward, side, (k & key_a) != 0, !(k & key_b)), world);
			traces = world.traces - before;
			acc -= tick_period;
			++ran;
		}
		if (ran)
			tick_cycles = (cycles() - t0) / ran;
		const uint32_t t1 = cycles();
		renderer::render(camera_between(prev, w.player, fraction_of_tick(acc), yaw8 >> 8, pitch8 >> 8), back());
		const uint32_t render_cycles = cycles() - t1;
		char * p = hud::cat(line, fps_text(frame_cycles, num));
		p = hud::cat(p, " FPS R");
		p = hud::cat(p, hud::utoa(render_cycles / 16777, num));
		p = hud::cat(p, " T");
		p = hud::cat(p, hud::utoa(tick_cycles / 16777, num));
		p = hud::cat(p, " MS ");
		p = hud::cat(p, hud::utoa(traces, num));
		hud::cat(p, " TR");
		hud::text(back(), 2, 2, line);
		flip();
		now = cycles();
		frame_cycles = now - frame_mark;
		frame_mark = now;
	}
}

#else

// The PC: phase 1's ticks, from the same start, for the hash. Reads the two blobs.
static std::vector<uint8_t> read_file(const char * path) {
	std::vector<uint8_t> b;
	FILE * f = fopen(path, "rb");
	if (!f)
		return b;
	int ch;
	while ((ch = fgetc(f)) != EOF)
		b.push_back(static_cast<uint8_t>(ch));
	fclose(f);
	return b;
}

int main(int argc, char ** argv) {
	if (argc < 3) {
		fprintf(stderr, "usage: %s MAP.bin HULLS.bin\n", argv[0]);
		return 1;
	}
	std::vector<uint8_t> map = read_file(argv[1]), hull = read_file(argv[2]);
	if (map.size() < 8 || !hulls::load_hulls(hull.data(), hulls_)) {
		fprintf(stderr, "bad blob\n");
		return 1;
	}
	ground_ = map::ground_of(map.data());
	set_level(map.data());
	run_ticks(walk_script::start_of(map.data()), true);
	return 0;
}

#endif
