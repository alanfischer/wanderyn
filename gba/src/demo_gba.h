// The demo ROM's side of platform_gba.cpp (GBA_DEMO, `make demo`): the whole game played by the
// autopilot (../native/wanderyn/autopilot.h), as the PC simulator's `play` mode plays it on the
// calculator's screen, but on the GBA's own clock, at its own speed, with its sound: tools/demo.sh
// records every screen mGBA shows and all it plays, as a capture card would.
//
// The autopilot gives each tick's keys (game::drive), so the GBA plays the simulator's game tick for
// tick at its own frame rate: the run logs autopilot::line each second of the game, as the
// simulator does, and how much of the run the autopilot took (about 1%).
//
// Included by platform_gba.cpp alone, after its own helpers and before its platform functions.
#pragma once
#include "autopilot.h"
#include "hud.h"
#include "story.h"

namespace demo {

constexpr uint32_t thirtieth = 559241; // 1/30 s of the CPU's 2^24 cycles a second

int frames = 0; // frames shown
uint64_t clock = 0; // cycles since the start, 64 bits (32 last 256 s)
uint32_t clock_last = 0;
uint32_t logged_tick = 0; // the tick autopilot::line last logged
uint64_t autopilot_cycles = 0;
int entered = -1; // the second the cathedral was entered

int thirtieths() {
	const uint32_t now = gba::cycles();
	clock += now - clock_last;
	clock_last = now;
	return static_cast<int>(clock / thirtieth);
}

// The autopilot's keys for a tick, timed.
uint32_t timed_tick() {
	const uint32_t t0 = gba::cycles();
	const uint32_t a = autopilot::each_tick();
	autopilot_cycles += gba::cycles() - t0;
	return a;
}

uint32_t actions() {
	game::drive(timed_tick);
	return 0; // the frame's own keys: none
}

void log_end() {
	char line[128], num[12];
	char * p = hud::cat(hud::cat(line, hud::utoa(frames, num)), " frames in ");
	p = hud::cat(hud::cat(p, hud::utoa(thirtieths() / 30, num)), " s, the cathedral entered at second ");
	hud::cat(p, entered < 0 ? "-1" : hud::utoa(entered, num));
	gba::log(line);
	p = hud::cat(hud::cat(line, "the autopilot: "), hud::utoa(static_cast<uint32_t>(autopilot_cycles / frames), num));
	p = hud::cat(hud::cat(p, " cycles a frame, "), hud::tenths(static_cast<uint32_t>(autopilot_cycles * 1000 / clock), num));
	hud::cat(p, "% of the run");
	gba::log(line);
}

} // namespace demo

namespace platform {

void present() {
	using namespace demo;
	// The next frame's keys.
	char line[160];
	if (autopilot::line(line, &logged_tick))
		gba::log(line);
	const int t = thirtieths(); // each frame, so its 32-bit cycles never wrap unseen
	if (entered < 0 && game::current_level() == game::cathedral)
		entered = t / 30;
	queue();
	frames++;
}

} // namespace platform
