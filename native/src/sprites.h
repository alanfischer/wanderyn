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
enum anim : uint8_t { idle, run, talk, anims };

// One sprite of a frame, as the game hands it to the platform (platform.h's present): column
// column of sheet sheet, seen from direction dir, its origin at feet (Q16 map units).
struct item {
	int sheet, column, dir;
	int32_t feet[3];
};

// Where the renderer's frame is on an RGB565 screen: as the calculator's blit scales it.
struct screen {
	uint16_t * px;
	int stride; // pixels a row
	int x0, y0; // the frame's top left
	int xscale; // screen pixels a renderer column
	int yscale2; // screen pixels a renderer row, times two: row r covers r yscale2 / 2 on
};

// Adds blob, sprites.py's output (one or more sheets), read in place where it stays: on the
// calculator, an entry of the resource pack (resources.h). False if it isn't one, or if there
// are too many.
bool add(const uint8_t * blob);
void clear();
// The sheet named name ("Bob"), or -1.
int sheet_of(const char * name);
// The column of sheet s's anim a that shows ms into it (looping).
int column_of(int s, anim a, uint32_t ms);
// Which direction a sprite facing yaw is seen from, by a camera at eye (1024 to a turn).
int dir_of(int yaw, const int32_t pos[3], const int32_t eye[3]);
// Draws column c of sheet s, seen from direction d, its origin at feet (Q16 map units), over the
// renderer's last frame where it lies on s. Draw the farthest first. Not a sheet packed for OBJ
// hardware (flag_obj): those are the platform's to draw.
void draw(const screen & to, int s, int c, int d, const int32_t feet[3]);

// For a platform that draws the sprites itself (the GBA, with its OBJ hardware).
constexpr uint16_t flag_add = 1; // a fire: its light is added to what is behind it
constexpr uint16_t flag_obj = 2; // packed for OBJ hardware: sprites.py --gba
struct sheet_info {
	int cell, below; // the cell's pixels across and up, and those under the origin
	uint16_t flags;
	const uint16_t * colours; // 16; 0 is never drawn. BGR555 with flag_obj, else RGB565
};
bool info_of(int s, sheet_info & out);
// Column c of sheet s seen from direction d (as sprites.py lays a frame out), or null.
const uint8_t * frame_of(int s, int c, int d);
// Where sheet s's cell lands for a thing at feet, in Q16 screen pixels: its top left, and its size
// across and down. False if it isn't shown: behind, beyond the far plane, or under a pixel.
struct placed {
	int64_t left, top, cw, ch;
	int32_t z; // Q16 view z, for renderer::fog_of
};
bool place(const screen & to, int s, const int32_t feet[3], placed & out);

} // namespace sprites
