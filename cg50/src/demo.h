// The fx-CG50 demo: the GBA spike's renderer (gba/src/render.cpp, unchanged) in the cathedral,
// its 120-column frame scaled up onto the calculator's 396 x 224 screen. The player walks it with
// the GBA walk's physics and collision (walk.h), or flies through it. Platform
// free: platform.h is all it calls, so the PC simulator runs exactly this.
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

// blob: the map, converted with --big-endian for the calculator (its SH4 runs add-ins
// big-endian), or as is on the PC; hulls: its collision hulls (convert_hulls.py), the same way.
// False if either is rejected.
bool init(const uint8_t * blob, const uint8_t * hulls);
// One frame: read the keys, move, render, scale onto vram() and present(). False once EXIT is
// pressed.
bool frame();

void set_view(int v);
int current_view();
// The camera at benchmark camera i (the converter samples 64 around the map); walking, the player
// stands there.
void jump_to(int i);

struct frame_info {
	uint32_t frame_us, render_us, blit_us;
	uint32_t tick_us; // the player's tick, walking (the last frame's mean)
	int traces; // the traces a tick made
};
frame_info last_frame();

} // namespace demo
