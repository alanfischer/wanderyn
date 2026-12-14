// Walking the cathedral: the renderer (spike 0a), the hull trace (0b) and a player moving
// through it (src/pmove.h), in one frame, as a game would run them.
//
// A scripted player wanders the map from the player start: it walks and sprints, turns when
// something stops it, strafes and jumps now and then. The script reads only the player's own
// state, so the same ticks come out however the frames fall. On the GBA, at boot:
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

#include "hud.h"
#include "hull_blob.h"
#include "pmove.h"
#include "tables.h"

#if defined(__arm__)
#include "gba.h"
#include "render.h"
#include "screen.h"
extern "C" const uint8_t map_blob[], hull_blob[];
#else
#include <vector>

#include "map.h"
#define EWRAM_BSS
#endif

namespace {

using F = pmove::F;

// The map blob's ground, on the island; none elsewhere. Set once the blob is in hand.
const map::ground * ground_ = nullptr;

const map::ground * ground_of(const uint8_t * blob) {
	const map::header * h = reinterpret_cast<const map::header *>(blob);
	return h->sec[map::sec_ground].count ? reinterpret_cast<const map::ground *>(blob + h->sec[map::sec_ground].offset)
	                                     : nullptr;
}

constexpr int bench_ticks = 1200; // a minute of play
constexpr int replay_ticks = 600; // half a minute, per view

// Where the walk starts: the renderer blob's camera 0, the player start, at eye height. On the
// island, camera 1: the start is on a steep shore at the south tip, which leads the walk into the
// sea, while the converter puts the other cameras on its land, away from the shore.
struct start_pose {
	int32_t eye[3]; // Q16
	int yaw;
};

start_pose start_of(const uint8_t * blob) {
	map::header h;
	map::camera c;
	memcpy(&h, blob, sizeof h);
	memcpy(&c, blob + h.sec[map::sec_cameras].offset + (h.sec[map::sec_ground].count ? sizeof c : 0), sizeof c);
	return start_pose { { c.pos[0], c.pos[1], c.pos[2] }, c.yaw };
}

// Facing and turning, 1024 to a turn as the renderer has it: forward is (cos, sin, 0).
F cos_of(int yaw) { return F::from_raw(sin_q14[(yaw & 1023) + 256] * 4); }
F sin_of(int yaw) { return F::from_raw(sin_q14[yaw & 1023] * 4); }

// The input: move forward, back, or strafe in the facing, normalised on the diagonals.
pmove::command make_command(int yaw, int forward, int side, bool jump, bool sprint) {
	pmove::command c;
	const F fx = cos_of(yaw), fy = sin_of(yaw); // forward
	const F rx = fy, ry = -fx; // right
	F x = fx * forward + rx * side, y = fy * forward + ry * side;
	if (forward && side) {
		const F half_root2 = pmove::lit(0.70710678);
		x = x * half_root2;
		y = y * half_root2;
	}
	c.wish[0] = x;
	c.wish[1] = y;
	c.jump = jump;
	c.sprint = sprint;
	return c;
}

// The scripted player. All integer state, seeded, and fed only the player's own state.
struct wanderer {
	uint32_t seed = 0x2545F491u;
	int yaw = 0, target = 0;
	int hold = 0; // ticks left of the current mood
	bool sprint = true;
	int side = 0;
	F last[2] = {};
	int moving_for = 0;
	bool keep_dry = false; // on the island: the sea is all round it, so the shore turns it back

	// The sea 64 units ahead, where the ground dips below the water's level.
	bool sea_ahead(const pmove::player & p) const {
		const F x = p.origin[0] + cos_of(yaw) * 64, y = p.origin[1] + sin_of(yaw) * 64;
		return ground_trace::height(*ground_, x.raw, y.raw) < ground_->base;
	}

	uint32_t next() {
		seed = seed * 1664525u + 1013904223u;
		return seed >> 16;
	}

	pmove::command step(const pmove::player & p) {
		const F dx = p.origin[0] - last[0], dy = p.origin[1] - last[1];
		last[0] = p.origin[0];
		last[1] = p.origin[1];
		// Stopped by something, once up to speed, walking or swimming (or, on the island, wedged
		// in a gully too steep to stand in): turn away from it, a quarter turn or more.
		const bool stalled =
		    (p.on_ground || p.in_water || keep_dry) && moving_for > 10 && dx * dx + dy * dy < pmove::lit(4);
		if (stalled && yaw == target) {
			target = (yaw + 256 + static_cast<int>(next() % 512)) & 1023;
			moving_for = 0;
		} else if (keep_dry && yaw == target && (p.in_water || sea_ahead(p))) { // back the way it came
			target = (yaw + 384 + static_cast<int>(next() % 256)) & 1023;
			moving_for = 0;
		}
		if (--hold <= 0) { // a new mood: drift the heading, walk or run, maybe strafe
			hold = 20 + static_cast<int>(next() % 60);
			target = (target + static_cast<int>(next() % 257) - 128) & 1023;
			sprint = next() % 4 != 0;
			side = next() % 5 == 0 ? (next() % 2 ? 1 : -1) : 0;
		}
		int d = ((target - yaw + 512) & 1023) - 512; // turn toward the target, 32 a tick
		if (d > 32)
			d = 32;
		if (d < -32)
			d = -32;
		yaw = (yaw + d) & 1023;
		++moving_for;
		const bool jump = p.on_ground && next() % 50 == 0;
		return make_command(yaw, 1, side, jump, sprint);
	}
};

struct walk_state {
	pmove::player player;
	wanderer bot;
};

walk_state start_at(const start_pose & s) {
	walk_state w;
	for (int i = 0; i < 3; ++i)
		w.player.origin[i] = F::from_raw(s.eye[i]);
	w.player.origin[2] = w.player.origin[2] - F::from_int(pmove::eye_above_origin);
	w.bot.yaw = w.bot.target = s.yaw & 1023;
	w.bot.keep_dry = ground_ != nullptr;
	w.bot.last[0] = w.player.origin[0];
	w.bot.last[1] = w.player.origin[1];
	return w;
}

uint64_t hash_player(uint64_t h, const pmove::player & p) {
	auto mix = [&](int32_t v) {
		for (int k = 0; k < 4; ++k) {
			h ^= static_cast<uint8_t>(v >> (8 * k));
			h *= 0x100000001b3ull;
		}
	};
	for (int i = 0; i < 3; ++i) {
		mix(p.origin[i].raw);
		mix(p.velocity[i].raw);
	}
	mix(p.on_ground);
	mix(p.in_water);
	mix(p.waterjump_ticks);
	return h;
}

hopbsp::hull<F> hulls_[4] EWRAM_BSS; // read once a trace: IWRAM is the renderer's
const pmove::config config_;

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
	pmove::world world { &hulls_[1], &hulls_[0], 0, ground_ };
	uint64_t h = 0xcbf29ce484222325ull;
	uint32_t walking = 0, swimming = 0;
	for (int t = 0; t < bench_ticks; ++t) {
		const pmove::command c = w.bot.step(w.player);
		const int traces_before = world.traces;
		const uint32_t t0 = cycles();
		pmove::tick(w.player, c, world, config_);
		tick_cycles_[t] = cycles() - t0;
		tick_traces_[t] = static_cast<uint32_t>(world.traces - traces_before);
		h = hash_player(h, w.player);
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
	pmove::world world { &hulls_[1], &hulls_[0], 0, ground_ };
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
			pmove::tick(w.player, c, world, config_);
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

	ground_ = ground_of(map_blob);
	const start_pose start = start_of(map_blob);
	bench(start);

	// Play.
	set_view(view);
	walk_state w = start_at(start);
	pmove::player prev = w.player;
	pmove::world world { &hulls_[1], &hulls_[0], 0, ground_ };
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
			pmove::tick(
			    w.player, make_command(yaw8 >> 8, forward, side, (k & key_a) != 0, !(k & key_b)), world, config_);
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
	ground_ = ground_of(map.data());
	run_ticks(start_of(map.data()), true);
	return 0;
}

#endif
