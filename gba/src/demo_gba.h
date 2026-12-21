// The demo ROM's side of platform_gba.cpp (GBA_DEMO, `make demo`): the whole game played by the
// autopilot (../native/src/autopilot.h), as the PC simulator's `play` mode plays it on the
// calculator's screen, but on the GBA's own clock, at its own speed, with its sound: tools/demo.sh
// records every screen mGBA shows and all it plays, as a capture card would.
//
// The autopilot takes none of the game's time where it can help it: it decides the next frame's
// keys in present(), after the frame is drawn and before the page flip, in the time the flip would
// wait for the vertical blank. Where the frame's work leaves too little of it, the frame takes a
// screen longer than played by hand: the run logs how often, and the autopilot's time; and its
// goal each second.
//
// Included by platform_gba.cpp alone, after its own helpers and before its platform functions.
#pragma once
#include "autopilot.h"
#include "hud.h"
#include "story.h"

namespace demo {

constexpr uint32_t screen_cycles = 280896; // a screen, vertical blank to vertical blank
constexpr uint32_t thirtieth = 559241; // 1/30 s of the CPU's 2^24 cycles a second

int frames = 0; // frames shown
uint64_t clock = 0; // cycles since the start, 64 bits (32 last 256 s)
uint32_t clock_last = 0;
uint32_t began = 0; // gba::cycles() at the vertical blank this frame began at
uint32_t next = 0; // the next frame's actions
uint64_t autopilot_cycles = 0;
int late = 0; // frames a screen later for the autopilot
int entered = -1; // the second the cathedral was entered
int logged = -1; // the second last logged

int thirtieths() {
	const uint32_t now = gba::cycles();
	clock += now - clock_last;
	clock_last = now;
	return static_cast<int>(clock / thirtieth);
}

char * itoa(int32_t v, char * p) { // signed, at p; the new end
	if (v < 0)
		*p++ = '-', v = -v;
	char num[12];
	return hud::cat(p, hud::utoa(static_cast<uint32_t>(v), num));
}

void log_state(int second) {
	game::autopilot v;
	game::autopilot_view(v);
	char line[160], num[12];
	char * p = hud::cat(hud::cat(line, "second "), hud::utoa(second, num));
	p = hud::cat(hud::cat(p, " frame "), hud::utoa(frames, num));
	p = hud::cat(hud::cat(p, ": level "), hud::utoa(game::current_level(), num));
	p = hud::cat(hud::cat(p, " step "), story::Step_names[v.step]);
	p = hud::cat(hud::cat(p, " goal "), autopilot::goal_name);
	p = hud::cat(hud::cat(p, " held "), v.held ? v.held : "-");
	p = hud::cat(p, " at");
	for (int i = 0; i < 3; i++)
		p = itoa(v.eye[i] >> 16, hud::cat(p, " "));
	p = itoa(v.yaw, hud::cat(p, " yaw "));
	gba::log(line);
}

uint32_t actions() { return next; }

void log_end() {
	char line[128], num[12];
	char * p = hud::cat(hud::cat(line, hud::utoa(frames, num)), " frames in ");
	p = hud::cat(hud::cat(p, hud::utoa(thirtieths() / 30, num)), " s, the cathedral entered at second ");
	hud::cat(p, entered < 0 ? "-1" : hud::utoa(entered, num));
	gba::log(line);
	p = hud::cat(hud::cat(line, "the autopilot: "), hud::utoa(static_cast<uint32_t>(autopilot_cycles / frames), num));
	p = hud::cat(hud::cat(p, " cycles a frame; frames a screen late for it: "), hud::utoa(late, num));
	p = hud::cat(hud::cat(p, ", the run "), hud::tenths(static_cast<uint32_t>(uint64_t(late) * screen_cycles * 1000 / clock), num));
	hud::cat(p, "% longer than by hand");
	gba::log(line);
}

} // namespace demo

namespace platform {

void present() {
	using namespace demo;
	// The next frame's keys, in the flip's wait.
	const uint32_t drawn = gba::cycles();
	const int t = thirtieths();
	next = autopilot::actions(t);
	if (t / 30 != logged) {
		logged = t / 30;
		log_state(logged);
	}
	if (entered < 0 && game::current_level() == game::cathedral)
		entered = t / 30;
	const uint32_t done = gba::cycles();
	autopilot_cycles += done - drawn;
	if ((done - began) / screen_cycles != (drawn - began) / screen_cycles)
		late++; // past the vertical blank the flip would have waited for
	flip();
	began = gba::cycles();
	frames++;
}

} // namespace platform
