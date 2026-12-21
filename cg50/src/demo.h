// The fx-CG50 demo: the renderer the GBA uses (native/src/render.cpp) on the island and then in the
// cathedral, its 120- or 240-column frame scaled up onto the calculator's 396 x 224 screen. The player
// walks with the GBA walk's physics and collision (walk.h), or flies. As in the game, the player
// starts on the island, where Bob, Jeff and Fred play their parts in the story (native/src/story.h,
// carried out by native/src/cast.h, drawn as sprites), and goes down into the cathedral at the
// island's way in (the game's story_manager.gd, LoadLevel2). Platform free: platform.h is all it calls, so the PC simulator
// runs exactly this.
#pragma once
#include <stdint.h>

namespace demo {

// A view: how many rows and columns the renderer draws and its vertical focal length (render.h),
// and how the frame lands on the screen. Every view keeps the picture square on screen: the
// renderer's horizontal focal length is half its columns, so focal = columns / 2 * xscale /
// yscale, and the renderer also needs 240 / focal to be a whole even number (its ky), so focal
// is 120 or 60.
struct view {
	int rows, focal, columns;
	int xscale2; // screen pixels per column, times two (3: 240 columns over 360 pixels)
	int yscale2; // screen pixels per row, times two (3: each row 1.5 pixels tall)
	const char * label;
};
inline constexpr view views[] = {
	{ 148, 120, 120, 6, 3, "BIG" }, // 360 x 222, rows alternately 1 and 2 pixels tall
	{ 160, 120, 120, 4, 2, "GBA" }, // 240 x 160: the GBA's full view, pixel for pixel
	{ 74, 60, 120, 6, 6, "FAST" }, // 360 x 222 in 3 x 3 blocks: a quarter of BIG's pixels
	{ 148, 120, 240, 3, 3, "SHARP" }, // 360 x 222, columns and rows alternately 1 and 2 pixels: twice BIG's pixels
};
inline constexpr int sharp_view = 3; // the one the demo starts in, with the CPU's clock fast

// A map: its blob, converted with --big-endian for the calculator (its SH4 runs add-ins
// big-endian), or as is on the PC; and its collision hulls (convert_hulls.py), the same way.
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
// Where the story is (native/src/story.h's step).
int story_step();
// What each darkling is doing, a letter each (cast.h's darklings_report), into out; how many.
int darklings(char * out, int size);
// What the golem is doing ("STAND", "ROAR"...) and its health, thousandths; null if there is none.
const char * golem(int32_t & health);
// One frame: read the keys, move, render, scale onto vram() and present(). False once EXIT is
// pressed.
bool frame();

void set_view(int v);
// The camera at eye (Q16 map units) facing yaw (1024 to a turn), level; walking, the player
// stands there if it fits, else at the map's start.
void place(const int32_t eye[3], int yaw);
// The camera at benchmark camera i of the map it's in (the converter samples 64 around a map);
// walking, the player stands there.
void jump_to(int i);

} // namespace demo
