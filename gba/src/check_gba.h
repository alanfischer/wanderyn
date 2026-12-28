// The check ROM's side of platform_gba.cpp (GBA_CHECK, `make check`): the keys from a script, a
// clock that moves 1/30 s a frame, and the frames the script marks logged as "SHOT name" for
// tools/mgba_run.c to save. The scripts are cg50/sim/main.cpp's, on the GBA's buttons, and its
// clock is the simulator's, so they play out as they do there, one after the other:
//   walk   from the island's start into the cathedral, which must be entered at the same frame
//          (frame10NN); before it, the walk's check on each map (walk.h), logged as WALK_HASH for
//          the Makefile to hold against the PC's
//   story  the island's story from its start, watched from where the soldiers are (story1NNNN,
//          with the story's step logged as the simulator prints it)
//   props  each kind of prop on each map, from four sides (prop1NN)
//   fight  the simulator's darklings: the oar picked up by the lifeboat, held on the screen, then
//          swung at a darkling that comes for the player (fight1NNN)
//   end    the simulator's golem: shot till it falls, its portal, the credits, and on the black
//          after them a button, which must start the game again on the island (end1NNN)
//
// Included by platform_gba.cpp alone, after its own helpers and before its platform functions.
#pragma once
#include "hud.h"
#include "story.h"
#include "walk.h"

namespace check {

// Buttons held over frames (key_bits, and quit), and where the camera is put.
constexpr uint16_t quit = 0x8000;
struct step {
	int from, to;
	uint16_t keys;
};
struct put {
	int frame;
	int32_t eye[3]; // map units
	int yaw;
};

const step walk_script[] = {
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
};
const put walk_puts[] = {
	{ 96, { -1000, 150, 3260 }, 0 },
};
const int walk_saves[] = { 9, 39, 74, 94, 97, 110, 125, 141, 144, 160, 190, 204 };
constexpr int walk_frames = 205;

// The story: fly, then watch from where the puts put the camera.
const step story_script[] = {
	{ 0, 1, key_start },
};
const put story_puts[] = {
	{ 2, { -40, 60, -2768 }, 768 }, // east of Bob, facing Bob: the talk, then the run past
	{ 560, { -330, 60, -2600 }, 956 }, // by Bob's first point
	{ 1300, { 2230, 60, -420 }, 535 }, // by Jeff and Fred: they take turns
	{ 2360, { 2672, 60, 272 }, 0 }, // over the sword in the shack, which Jeff told of: it is the player's
	{ 2380, { 2170, 60, -830 }, 756 }, // by their first points, near enough to send them off
};
const int story_saves[] = { 20, 300, 600, 700, 900, 1320, 1400, 1600, 1900, 2200, 2300, 2400, 2470, 2600, 3000, 3500 };
constexpr int story_frames = 3600;

// The props: for each, the map, then (flying) the camera a few metres from it, saved after 8 frames.
struct look {
	int level;
	int32_t eye[3];
	int yaw;
};
const look prop_looks[] = {
	{ 0, { 2542, 104, 272 }, 768 }, { 0, { 2672, 104, 402 }, 0 }, // sword
	{ 0, { 2802, 104, 272 }, 256 }, { 0, { 2672, 104, 142 }, 512 },
	{ 0, { -882, 40, 2208 }, 768 }, { 0, { -752, 40, 2338 }, 0 }, // talltorch
	{ 0, { -622, 40, 2208 }, 256 }, { 0, { -752, 40, 2078 }, 512 },
	{ 0, { -868, -66, -3424 }, 768 }, { 0, { -608, -66, -3164 }, 0 }, // lifeboat
	{ 0, { -348, -66, -3424 }, 256 }, { 0, { -608, -66, -3684 }, 512 },
	{ 0, { -642, -6, -3264 }, 768 }, { 0, { -512, -6, -3134 }, 0 }, // oar
	{ 0, { -382, -6, -3264 }, 256 }, { 0, { -512, -6, -3394 }, 512 },
	{ 0, { -18, 88, -2800 }, 768 }, { 0, { 112, 88, -2670 }, 0 }, // candle
	{ 0, { 242, 88, -2800 }, 256 }, { 0, { 112, 88, -2930 }, 512 },
	{ 0, { 2030, 72, 64 }, 768 }, { 0, { 2160, 72, 194 }, 0 }, // book
	{ 0, { 2290, 72, 64 }, 256 }, { 0, { 2160, 72, -66 }, 512 },
	{ 0, { -930, 88, 3056 }, 768 }, { 0, { -800, 88, 3186 }, 0 }, // torch
	{ 0, { -670, 88, 3056 }, 256 }, { 0, { -800, 88, 2926 }, 512 },
	{ 1, { -1154, 104, 512 }, 768 }, { 1, { -1024, 104, 642 }, 0 }, // torch
	{ 1, { -894, 104, 512 }, 256 }, { 1, { -1024, 104, 382 }, 512 },
	{ 1, { -802, -24, 48 }, 768 }, { 1, { -672, -24, 178 }, 0 }, // talltorch
	{ 1, { -542, -24, 48 }, 256 }, { 1, { -672, -24, -82 }, 512 },
	{ 1, { -738, -8, 48 }, 768 }, { 1, { -608, -8, 178 }, 0 }, // crossbow
	{ 1, { -478, -8, 48 }, 256 }, { 1, { -608, -8, -82 }, 512 },
};
// The fight (the simulator's darklings), walking: onto the oar by the lifeboat, then east of the
// darkling at x 1920, z -1024 that goes for the player, facing it; then swings as it comes.
constexpr uint16_t key_swing = key_b;
const step fight_script[] = {
	{ 200, 201, key_swing }, { 220, 221, key_swing }, { 240, 241, key_swing }, { 260, 261, key_swing },
	{ 280, 281, key_swing }, { 300, 301, key_swing }, { 320, 321, key_swing }, { 340, 341, key_swing },
	{ 360, 361, key_swing }, { 380, 381, key_swing }, { 400, 401, key_swing }, { 420, 421, key_swing },
};
const put fight_puts[] = {
	{ 20, { -512, 120, -3264 }, 256 }, // on the oar
	{ 60, { 1760, 200, -1024 }, 768 }, // four metres east of the darkling, facing it
	{ 75, { 1767, 140, -960 }, 0 }, // back a step, facing south: where it landed
};
const int fight_saves[] = { 30, 61, 63, 65, 67, 70, 78, 84, 90, 100, 110, 125, 140, 160, 200, 205, 225, 300 };
constexpr int fight_frames = 440;
// The end (the simulator's golem), walking, from the cathedral's start.
const step end_script[] = {
	{ 170, 171, key_swing }, { 190, 191, key_swing }, { 210, 211, key_swing }, { 230, 231, key_swing },
	{ 250, 251, key_swing }, { 270, 271, key_swing }, { 290, 291, key_swing }, { 310, 311, key_swing },
	{ 330, 331, key_swing }, { 350, 351, key_swing }, { 370, 371, key_swing }, { 390, 391, key_swing },
	{ 470, 471, key_a }, { 510, 511, key_swing }, { 550, 551, key_a }, { 590, 591, key_swing }, // the credits
	{ 630, 631, key_a }, { 670, 671, key_swing },
	{ 740, 742, key_l }, // on the black: any button
};
const put end_puts[] = {
	{ 5, { -608, 40, 48 }, 256 }, // on the crossbow
	{ 20, { -1424, 530, 480 }, 512 }, // 14 m south of the golem, facing it
	{ 60, { -1424, 530, 680 }, 512 }, // 9 m: it roars
	{ 420, { -1040, 530, 960 }, 512 }, // into the portal it left
};
const int end_saves[] = { 100, 176, 178, 180, 182, 410, 500, 660, 735, 745, 795 };
constexpr int end_frames = 800;

constexpr int look_frames = 8;
constexpr int num_looks = sizeof prop_looks / sizeof prop_looks[0];

enum phase { walking, telling, looking, fighting, ending, done };
phase now = walking;
bool props_flying = false; // Start pressed since the last map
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

namespace check {

void place(const int32_t eye_units[3], int yaw) {
	int32_t eye[3];
	for (int i = 0; i < 3; i++)
		eye[i] = eye_units[i] << 16;
	game::place(eye, yaw);
}

template <int N, int M>
uint16_t follow(const step (&script)[N], const put (&puts)[M]) {
	for (const put & p : puts)
		if (p.frame == frame_no)
			place(p.eye, p.yaw);
	uint16_t held = 0;
	for (const step & s : script)
		if (frame_no >= s.from && frame_no < s.to)
			held |= s.keys;
	return held;
}

uint16_t look_keys() {
	const int i = frame_no / look_frames, f = frame_no % look_frames;
	const look & l = prop_looks[i];
	if (f == 0 && game::current_level() != l.level) {
		game::enter(l.level); // walking, at its start
		props_flying = false;
	}
	if (f == 1 && !props_flying) {
		props_flying = true;
		return key_start; // fly
	}
	if (f == 3)
		place(l.eye, l.yaw);
	return 0;
}

// Shown for two whole frames more, so that mgba_run saves this one.
void save(const char * name, int n) {
	log_number(name, n);
	for (int i = 0; i < 2; i++)
		wait_vblank();
}

// This frame, if it is one of those marked.
template <int N>
void save_at(const int (&frames)[N], const char * name) {
	for (int s : frames)
		if (s == frame_no)
			save(name, 1000 + s); // frame1009: names that sort
}

// The sprites' time each frame (sprites_gba.h): its average and its most.
uint32_t sprite_cycles, sprite_most, sprite_frames, mask_total;
void sprite_time() {
	mask_total += gba_sprites::mask_cycles;
	const uint32_t c = gba_sprites::mask_cycles + gba_sprites::draw_cycles;
	gba_sprites::mask_cycles = gba_sprites::draw_cycles = 0;
	sprite_cycles += c;
	sprite_most = c > sprite_most ? c : sprite_most;
	sprite_frames++;
}
void log_sprite_time() {
	log_number("sprites, us a frame on average: ", platform::ticks_to_us(sprite_cycles / sprite_frames));
	log_number("sprites, us at most: ", platform::ticks_to_us(sprite_most));
	log_number("  of which masks, us a frame: ", platform::ticks_to_us(mask_total / sprite_frames));
}

void next(phase p) {
	now = p;
	frame_no = 0;
	if (p != done)
		game::enter(p == ending ? game::cathedral : game::island); // walking at its start, the story at its own, as the simulator starts
}

} // namespace check

namespace platform {

uint16_t keys() {
	switch (check::now) {
	case check::walking:
		return check::follow(check::walk_script, check::walk_puts);
	case check::telling:
		return check::follow(check::story_script, check::story_puts);
	case check::looking:
		return check::look_keys();
	case check::fighting:
		return check::follow(check::fight_script, check::fight_puts);
	case check::ending:
		return check::follow(check::end_script, check::end_puts);
	default:
		return check::quit;
	}
}

uint32_t ticks() { return check::clock; }

void present() {
	using namespace check;
	flip();
	sprite_time();
	switch (now) {
	case walking:
		if (!in_cathedral && game::current_level() == game::cathedral) {
			in_cathedral = true;
			log_number("CATHEDRAL entered at frame ", frame_no);
		}
		save_at(walk_saves, "SHOT frame");
		break;
	case telling:
		for (int s : story_saves)
			if (s == frame_no) {
				char line[64], num[12];
				char * p = hud::cat(hud::cat(line, "frame "), hud::utoa(s, num));
				hud::cat(hud::cat(p, ": story step "), hud::utoa(game::story_step(), num));
				gba::log(line); // as the simulator prints it
				save("SHOT story", 10000 + s);
			}
		break;
	case looking:
		if (frame_no % look_frames == look_frames - 1)
			save("SHOT prop", 100 + frame_no / look_frames);
		break;
	case fighting:
		save_at(fight_saves, "SHOT fight");
		break;
	case ending:
		if (frame_no == 738 && game::in_credits())
			log_number("ENDED, the credits over by frame ", frame_no);
		if (frame_no == 745 && !game::in_credits() && game::current_level() == game::island && game::story_step() == story::FIRST_STEP)
			log_number("RESTARTED on the island by frame ", frame_no);
		save_at(end_saves, "SHOT end");
		break;
	default:
		break;
	}
	frame_no++;
	clock += 559241; // 1/30 s of the CPU's 2^24 cycles a second, as the simulator's clock
	if (now == walking && frame_no == walk_frames)
		next(telling);
	else if (now == telling && frame_no == story_frames)
		next(looking);
	else if (now == looking && frame_no == num_looks * look_frames)
		next(fighting);
	else if (now == fighting && frame_no == fight_frames)
		next(ending);
	else if (now == ending && frame_no == end_frames)
		next(done);
}

} // namespace platform
