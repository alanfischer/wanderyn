// Wanderyn on the native builds: the game the fx-CG50 and the GBA both run, on platform.h alone.
// The renderer (render.h) draws the island and then the cathedral; the player walks with pmove's
// movement and hop::lite's collision (walk.h), or flies. As in the Godot game, the player starts
// on the island, where Bob, Jeff and Fred play their parts in the story (story.h, carried out by
// cast.h, drawn as sprites where the platform can), and goes down into the cathedral at the
// island's way in (the game's story_manager.gd, LoadLevel2). The PC simulator (cg50/sim) runs
// exactly this.
#pragma once
#include <stdint.h>

namespace game {

// A map: its blob (convert.py's, in the CPU's byte order: --big-endian for the calculator) and
// its collision hulls (convert_hulls.py's, the same way).
struct level {
	const uint8_t * map;
	const uint8_t * hulls;
};
enum { island = 0, cathedral = 1, num_levels = 2 };

// The maps, island first, and the player at the island's start, with the sprites in the
// platform's resource pack (without one, the soldiers play their part unseen). False if a map's
// blob is rejected.
bool init(const level & island_level, const level & cathedral_level);
// The player at map l's start (island or cathedral), walking: the map's info_player_start, its
// camera 0. False if its blob is rejected.
bool enter(int l);
int current_level();
// Where the story is (story.h's step).
int story_step();
// What each darkling is doing, a letter each (cast.h's darklings_report), into out; how many.
int darklings(char * out, int size);
// What the golem is doing ("STAND", "ROAR"...) and its health, thousandths; null if there is none.
const char * golem(int32_t & health);
// The world's ticks so far (20 a second), and a hash of the world after the last: the player,
// the cast and the story. The same keys tick by tick give the same hashes at any frame rate.
uint32_t ticks_run();
uint64_t world_hash();
// Each tick's keys from keys() instead of the frame's (platform::actions, which still chooses the
// view, the camera and the like): the autopilot's, which then plays the same game on every
// machine. Called before each tick, the credits' too, 20 times a second of the game.
void drive(uint32_t (*keys)());
// Whether the credits are showing (from the story's end at the portal).
bool in_credits();
// What the PC simulator's autopilot sees (cg50/sim): the camera, the story, where its actors
// (story::Actor) and points (story::Point) are, the nearest live foe and the weapons lying about.
// Q16 map units.
struct autopilot {
	int32_t eye[3];
	int yaw, pitch;
	bool flying;
	int step;
	const char * held;
	int32_t actor[4][3];
	bool present[4];
	int32_t point[12][3];
	bool has_point[12];
	int32_t foe[3], oar[3], crossbow[3], sword[3]; // foe: its chest, and only one the eye can see
	bool has_foe, foe_golem, has_oar, has_crossbow, has_sword;
	static constexpr int32_t foe_reach = 640; // map units across the ground: no foe farther is seen
};
bool autopilot_view(autopilot & out);
// The world after its last tick of a whole second (ticks_run a multiple of 20): what two machines
// playing the same game log alike, whatever their frame rates.
struct second {
	uint32_t tick;
	uint64_t hash; // world_hash()
	int level, step; // current_level(), story_step()
	int32_t eye[3]; // the camera, Q16 map units
	int yaw;
	const char * held; // what the player holds, or null
};
const second & last_second();
// One frame: read the actions, move, render, present(). False once the player quits.
bool frame();

// View v of the platform's (platform.h).
void set_view(int v);
// The camera at eye (Q16 map units) facing yaw (1024 to a turn), level; walking, the player
// stands there if it fits, else at the map's start.
void place(const int32_t eye[3], int yaw);
// The camera at camera i of the map it's in (the converter samples 64 around a map); walking,
// the player stands there.
void jump_to(int i);

} // namespace game
