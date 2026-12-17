// The fx-CG50 demo: the GBA spike's renderer (gba/src/render.cpp) on the island and then in the
// cathedral, its 120-column frame scaled up onto the calculator's 396 x 224 screen. The player
// walks with the GBA walk's physics and collision (walk.h), or flies. As in the game, the player
// starts on the island and goes down into the cathedral at the island's way in (the game's
// story_manager.gd, LoadLevel2). Platform free: platform.h is all it calls, so the PC simulator
// runs exactly this.
#pragma once
#include <stdint.h>

namespace demo {

// A view: how many rows the renderer draws and its vertical focal length (render.h), and how
// the frame lands on the screen. Every view keeps pixels square on screen: the renderer's
// horizontal focal length is 60 columns, so focal = 60 * xscale / yscale, and the renderer also
// needs 240 / focal to be a whole even number (its ky), so focal is 120 or 60.
struct view {
	int rows, focal;
	int xscale; // screen pixels per column
	int yscale2; // screen pixels per row, times two (3: each row 1.5 pixels tall)
	const char * label;
};
inline constexpr view views[] = {
	{ 148, 120, 3, 3, "BIG" }, // 360 x 222, rows alternately 1 and 2 pixels tall
	{ 160, 120, 2, 2, "GBA" }, // 240 x 160: the GBA's full view, pixel for pixel
	{ 74, 60, 3, 6, "FAST" }, // 360 x 222 in 3 x 3 blocks: a quarter of BIG's pixels
};
inline constexpr int num_views = sizeof views / sizeof views[0];

// A map: its blob, converted with --big-endian for the calculator (its SH4 runs add-ins
// big-endian), or as is on the PC; and its collision hulls (convert_hulls.py), the same way.
struct level {
	const uint8_t * map;
	const uint8_t * hulls;
};
enum { island = 0, cathedral = 1, num_levels = 2 };

// The maps, island first, and the player at the island's start. False if a blob is rejected.
bool init(const level & island_level, const level & cathedral_level);
// The player at map l's start (island or cathedral), walking: the map's info_player_start, its
// camera 0. False if its blob is rejected.
bool enter(int l);
int current_level();
// Where the island's way into the cathedral is (Q16 map units), and how near the player has to
// come (map units): island.map's wanderyn_story LoadLevel2, and the game's 2 m. Walking, the
// player's origin; flying, the camera.
void exit_point(int32_t p[3]);
inline constexpr int32_t exit_reach = 80;
// One frame: read the keys, move, render, scale onto vram() and present(). False once EXIT is
// pressed.
bool frame();

void set_view(int v);
int current_view();
// The camera at eye (Q16 map units) facing yaw (1024 to a turn), level; walking, the player
// stands there if it fits, else at the map's start.
void place(const int32_t eye[3], int yaw);
// The camera at benchmark camera i of the map it's in (the converter samples 64 around a map);
// walking, the player stands there.
void jump_to(int i);

struct frame_info {
	uint32_t frame_us, render_us, blit_us;
	uint32_t tick_us; // the player's tick, walking (the last frame's mean)
	int traces; // the traces a tick made
};
frame_info last_frame();

} // namespace demo
