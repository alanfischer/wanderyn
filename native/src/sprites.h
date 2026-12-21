// Sprites drawn over the renderer's frame once it is on the screen, at the screen's own
// resolution: the soldiers and the props, prerendered from the game's own scenes
// (native/tools/render_sprites.gd) and packed by native/tools/sprites.py, which describes the
// data. A sprite stands on a point (the thing's origin), seen from one of eight directions,
// scaled with distance and faded into the map's fog. With RENDER_DEPTH (the fx-CG50's build) each
// pixel is tested against the frame's depth, so walls, hills and the HUD's text hide it; without,
// it is drawn over all. A fire is a billboard, the same from every side, whose light is added to
// what is behind it.
#pragma once
#include <stdint.h>

namespace sprites {

constexpr int dirs = 8;
// The animations a sheet can have (sprites.py's ANIM_NAMES): a sheet without one plays its first.
// The darklings' roll, stand, attack, leap and die play once, and the golem's roar, attack (its
// throw) and die.
enum anim : uint8_t { idle, run, talk, roll, stand, attack, leap, die, roar, anims };

// Where the renderer's frame is on an RGB565 screen: as the calculator's blit scales it.
struct screen {
	uint16_t * px;
	int stride; // pixels a row
	int x0, y0; // the frame's top left
	int xscale2; // screen pixels a renderer column, times two (3: 240 columns over 360 pixels)
	int yscale2; // screen pixels a renderer row, times two: row r covers r yscale2 / 2 on
};

// Adds blob, sprites.py's output (one or more sheets), read in place where it stays: on the
// calculator, an entry of the resource pack (resources.h). False if it isn't one, or if there
// are too many.
bool add(const uint8_t * blob);
void clear();
// The sheet named name ("Bob"), or -1.
int sheet_of(const char * name);
// The column of sheet s's anim a that shows ms into it: looping, or played once (its last column
// from its end on).
int column_of(int s, anim a, uint32_t ms, bool once = false);
// Which direction a sprite facing yaw is seen from, by a camera at eye (1024 to a turn).
int dir_of(int yaw, const int32_t pos[3], const int32_t eye[3]);
// Draws column c of sheet s, seen from direction d, its origin at feet (Q16 map units), over the
// renderer's last frame where it lies on s. Draw the farthest first.
void draw(const screen & to, int s, int c, int d, const int32_t feet[3]);
// A round spot of radius (Q16 map units, a pixel at least) at pos, in colour (RGB565), into the
// fog and hidden behind what is nearer as a sprite is; glow adds its light to what is behind,
// scaled by level (256 whole). A crossbow bolt, and its burst.
void spot(const screen & to, const int32_t pos[3], int32_t radius, uint16_t colour, bool glow = false, int level = 256);

} // namespace sprites
