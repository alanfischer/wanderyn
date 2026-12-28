// The frame loop every game runs on, on every machine: it reads the actions, ticks the world 20
// times a second whatever the frame rate, moves the player (walking by walk.h, or flying by
// flight.h) and the camera, and draws the frame between the last two ticks with its HUD. The game
// is app.h's functions; the machine platform.h's.
#pragma once
#include <stdint.h>

#include "flight.h"
#include "render.h"

namespace loop {

// A map: its blob (convert.py's, in the CPU's byte order: --big-endian for the calculator) and
// its collision hulls (convert_hulls.py's, the same way).
struct level {
	const uint8_t * map;
	const uint8_t * hulls;
};

// The loop from its beginning, before the first map: the clock, the first view.
void start();
// The time starts now: after the first map is loaded.
void started();
// The key help, shown a while.
void show_help();

// A map loaded, to be drawn and walked. False if a blob is rejected. The game then puts its things
// on it, and begins it:
bool load(const level & l);
// The player at the loaded map's start, walking, with banner shown a while (null for none; it is
// kept, not copied). The next camera steps through tour, tour_len of the map's cameras, or with
// none through all of them.
void begin(const char * banner, const int * tour = nullptr, int tour_len = 0);

// The sprite sheets in the resource pack that wanted(name) says the map uses, loaded in place of the
// last map's, so that two maps' together needn't fit.
enum class sheets { all, some, no_pack };
sheets load_sheets(bool (*wanted)(const char * name));

// One frame: read the actions, move, render, present(). False once the player quits.
bool frame();
// The world's ticks so far (20 a second).
uint32_t ticks_run();
// Each tick's keys from keys() instead of the frame's (platform::actions, which still chooses the
// view, the camera and the like). Called before each tick, a screen's too.
void drive(uint32_t (*keys)());

// The player: the camera as of the last tick, where it faces, finer, and whether it flies.
const renderer::camera & camera();
const flight::aim & aim();
bool flying();
// Where the player is, Q16 map units: walking, the centre of its box; flying, the camera.
void player(int32_t pos[3]);

// View v of the platform's (platform.h).
void set_view(int v);
// The camera at eye (Q16 map units) facing yaw (1024 to a turn), level; walking, the player
// stands there if it fits, else at the map's start.
void place(const int32_t eye[3], int yaw);
// The camera at camera i of the map it's in (the converter samples 64 around a map); walking,
// the player stands there.
void jump_to(int i);

} // namespace loop
