// The check ROM's side of platform_gba.cpp (GBA_CHECK, `make check`): the keys from a script, a
// clock that moves 1/30 s a frame, and the frames the script marks logged as "SHOT name" for
// tools/mgba_run.c to save. The script is cg50/sim/main.cpp's, on the GBA's buttons, and its
// clock is the simulator's, so the walk and the story play out as they do there: the cathedral is
// entered at the same frame. Before the game, the walk's check on each map (walk.h), logged as
// WALK_HASH for the Makefile to hold against the PC's.
//
// Included by platform_gba.cpp alone, after its own helpers and before its platform functions.
#pragma once
#include "hud.h"
#include "walk.h"

namespace check {

// Buttons held over frames (key_bits, and quit), and where the camera is put.
constexpr uint16_t quit = 0x8000;
struct step {
	int from, to;
	uint16_t keys;
};
const step script[] = {
	// The island.
	{ 0, 10, 0 }, // the player start, the lifeboat, with the key help and the map's name
	{ 10, 40, key_up }, // run up the shore
	{ 40, 44, key_up | key_a }, // jump
	{ 44, 45, key_start }, // fly
	{ 45, 75, key_up | key_a },
	{ 75, 85, key_select | key_down }, // look down
	{ 95, 96, key_start }, // walk again
	// 96: placed at the island's north end, by the way into the cathedral, facing it
	{ 98, 125, key_up }, // to the hole and down it: the cathedral
	// The cathedral, from its start, walking: its corridor.
	{ 145, 158, key_left },
	{ 158, 191, key_up },
	{ 191, 195, key_up | key_a },
	{ 195, 205, key_up },
	{ 205, 206, quit },
};
struct put {
	int frame;
	int32_t eye[3]; // map units
	int yaw;
};
const put puts[] = {
	{ 96, { 1000, 3260, 150 }, 768 },
};
const int saves[] = { 9, 39, 74, 94, 97, 110, 125, 141, 144, 160, 190, 204 };

int frame_no = 0;
uint32_t clock = 0;
bool in_cathedral = false;

void log_number(const char * text, int n) {
	char line[64], num[12];
	hud::cat(hud::cat(line, text), hud::utoa(n, num));
	gba::log(line);
}

void walk_hashes() {
	const game::level maps[] = { { island_blob, island_hulls }, { cathedral_blob, cathedral_hulls } };
	const char * const names[] = { "island ", "cathedral " };
	for (int m = 0; m < 2; m++) {
		char line[64];
		char * p = hud::cat(hud::cat(line, "WALK_HASH "), names[m]);
		if (!walk::init(maps[m].map, maps[m].hulls)) {
			gba::log("WALK_HASH hull blob rejected");
			continue;
		}
		const uint64_t h = walk::script_hash(1200);
		for (int k = 60; k >= 0; k -= 4)
			*p++ = "0123456789abcdef"[(h >> k) & 15];
		*p = 0;
		gba::log(line);
	}
}

} // namespace check

namespace platform {

uint16_t keys() {
	for (const check::put & p : check::puts)
		if (p.frame == check::frame_no) {
			int32_t eye[3];
			for (int i = 0; i < 3; i++)
				eye[i] = p.eye[i] << 16;
			game::place(eye, p.yaw);
		}
	uint16_t held = 0;
	for (const check::step & s : check::script)
		if (check::frame_no >= s.from && check::frame_no < s.to)
			held |= s.keys;
	return held;
}

uint32_t ticks() { return check::clock; }

void present(const sprites::item *, int) {
	flip();
	if (!check::in_cathedral && game::current_level() == game::cathedral) {
		check::in_cathedral = true;
		check::log_number("CATHEDRAL entered at frame ", check::frame_no);
	}
	for (int s : check::saves)
		if (s == check::frame_no) {
			check::log_number("SHOT frame", 1000 + s); // frame1009: names that sort
			// Shown for two whole frames more, so that mgba_run saves this one.
			for (int i = 0; i < 2; i++) {
				while (REG_VCOUNT >= 160) {
				}
				while (REG_VCOUNT < 160) {
				}
			}
		}
	check::frame_no++;
	check::clock += 559241; // 1/30 s of the CPU's 2^24 cycles a second, as the simulator's clock
}

} // namespace platform
