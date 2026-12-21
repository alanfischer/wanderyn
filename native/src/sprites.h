// Sprites, the soldiers and the props, prerendered from the game's own scenes
// (native/tools/render_sprites.gd) and packed by native/tools/sprites.py, which describes the
// data. A sprite stands on a point (the thing's origin), seen from one of eight directions,
// scaled with distance and faded into the map's fog. With RENDER_DEPTH (the fx-CG50's build) each
// pixel is tested against the frame's depth, so walls, hills and the HUD's text hide it (draw(), at
// the screen's resolution over the scaled-up frame). The GBA masks them by the renderer's walk
// instead (gba/src/sprites_gba.h), with place() and raster(). A fire is a billboard, the same
// from every side, whose light is added to what is behind it.
#pragma once
#include <stdint.h>

namespace sprites {

constexpr int dirs = 8;
// The animations a sheet can have (sprites.py's ANIM_NAMES): a sheet without one plays its first.
// The darklings' roll, stand, attack, leap and die play once, and the golem's roar, attack (its
// throw) and die.
enum anim : uint8_t { idle, run, talk, roll, stand, attack, leap, die, roar, anims };

// One sprite of a frame, as the game hands it to the platform (platform.h's sprites_ahead): column
// column of sheet sheet, seen from direction dir, its origin at feet (Q16 map units). Or, with
// sheet -1, a spot (spot()): a crossbow bolt, a rock, a burst, at feet.
constexpr int spot_sheet = -1;
struct item {
	int16_t sheet, column;
	uint8_t dir;
	bool glow; // a spot's light, added to what is behind
	int16_t level; // a glow's, 256 whole
	uint16_t colour; // a spot's, RGB565
	int32_t radius; // a spot's, Q16 map units
	int32_t feet[3];
};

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
// The column of sheet s's anim a that shows done of whole into it, played once over whole, however
// long the sheet says it is (a held weapon's swing, as long as the game's swing).
int column_through(int s, anim a, uint32_t done, uint32_t whole);
// Which direction a sprite facing yaw is seen from, by a camera at eye (1024 to a turn).
int dir_of(int yaw, const int32_t pos[3], const int32_t eye[3]);
// Draws column c of sheet s, seen from direction d, its origin at feet (Q16 map units), over the
// renderer's last frame where it lies on s. Draw the farthest first. Not a sheet packed for OBJ
// hardware (flag_obj): those are the platform's to draw. A sheet on the screen (flag_screen) goes
// where it says, whatever feet and d are: draw it last.
void draw(const screen & to, int s, int c, int d, const int32_t feet[3]);
// A round spot of radius (Q16 map units, a pixel at least) at pos, in colour (RGB565), into the
// fog and hidden behind what is nearer as a sprite is; glow adds its light to what is behind,
// scaled by level (256 whole). A crossbow bolt, and its burst.
void spot(const screen & to, const int32_t pos[3], int32_t radius, uint16_t colour, bool glow = false, int level = 256);

// For a platform that draws the sprites its own way (the GBA, into its paletted frame).
constexpr uint16_t flag_add = 1; // a fire: its light is added to what is behind it
// On the screen rather than in the world: a held weapon, its cell the square at the right end of
// the view, as tall as it. draw() puts it there (behind the HUD's text alone); place() refuses it.
constexpr uint16_t flag_screen = 2;
struct sheet_info {
	int cell, below; // the cell's pixels across and up, and those under the origin
	uint16_t flags;
	const uint16_t * colours; // 16, RGB565; 0 is never drawn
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
// The square around a spot (an item with sheet spot_sheet) of radius at pos, as place()'s, for a
// platform that draws spots its own way: its centre is the square's, its radius half its side.
bool place_spot(const screen & to, const int32_t pos[3], int32_t radius, placed & out);

// a * 2^16 / b, floored, for a >= 0 and b > 0. A platform with a faster fixed16 divide (the GBA's,
// in ARM code in IWRAM: hop's HOP_FIXED16_DIV_RAW) gives it the cases that fit it, the same bits.
inline int64_t div16(int64_t a, int64_t b) {
#ifdef HOP_FIXED16_DIV_RAW
	if (a < 0x80000000LL && b < 0x80000000LL && (a >> 16) < b)
		return HOP_FIXED16_DIV_RAW(static_cast<int32_t>(a), static_cast<int32_t>(b));
#endif
	return (a << 16) / b;
}

// The pixels of frame f (frame_of's) of a cell cell pixels across, placed at at, inside screen
// columns [vx0, vx1) and rows [vy0, vy1): for each screen column, plot.column(x), then for each
// of its rows the frame covers, plot.pixel(y, i), i the sheet's colour (1 to 15). A screen pixel
// takes the frame pixel under its centre. Four divisions a sprite (div16); the rest steps in 32 bits.
template <class Plot>
void raster(const uint8_t * f, int cell, const placed & at, int vx0, int vx1, int vy0, int vy1, Plot & plot) {
	const int x0 = f[0], w = f[1]; // the columns with pixels; then each one's runs
	if (!w)
		return;
	const uint16_t * col_off = reinterpret_cast<const uint16_t *>(f + 2);
	const int64_t du = div16(int64_t(cell) << 16, at.cw), dv = div16(int64_t(cell) << 16, at.ch); // Q16 a pixel
	int xa = static_cast<int>((at.left + div16(int64_t(x0) << 16, du) + 0xFFFF) >> 16);
	int xb = static_cast<int>((at.left + div16(int64_t(x0 + w) << 16, du) + 0xFFFF) >> 16);
	xa = xa < vx0 ? vx0 : xa;
	xb = xb > vx1 ? vx1 : xb;
	// The rows whose centres are in the cell.
	int ya = static_cast<int>((at.top - 0x8000 + 0xFFFF) >> 16), yb = static_cast<int>((at.top + at.ch - 0x8000 + 0xFFFF) >> 16);
	ya = ya < vy0 ? vy0 : ya;
	yb = yb > vy1 ? vy1 : yb;
	if (ya >= yb)
		return;
	// Where each screen column and row centre falls in the cell, Q16: computed once, then stepped
	// in 32 bits, which floors to the same column and row as computing each anew.
	const int32_t su = static_cast<int32_t>(du), sv = static_cast<int32_t>(dv);
	const int32_t v0 = static_cast<int32_t>((((int64_t(ya) << 16) + 0x8000 - at.top) * dv) >> 16);
	int32_t uq = static_cast<int32_t>((((int64_t(xa) << 16) + 0x8000 - at.left) * du) >> 16);
	for (int x = xa; x < xb; x++, uq += su) {
		const int u = (uq >> 16) - x0;
		if (u < 0 || u >= w)
			continue;
		plot.column(x);
		const uint8_t * run = f + col_off[u]; // a row, a count, that many colours two to a byte
		int32_t v = v0;
		for (int y = ya; y < yb;) {
			const int r = v >> 16;
			while (run[0] != 0xFF && r >= run[0] + run[1])
				run += 2 + (run[1] + 1) / 2;
			if (run[0] == 0xFF)
				break;
			if (r < run[0]) { // rows above the run: on to its first
				const int32_t to = run[0] << 16;
				do {
					v += sv;
					y++;
				} while (v < to && y < yb);
				continue;
			}
			const int k = r - run[0];
			plot.pixel(y, (k & 1) ? run[2 + (k >> 1)] & 15 : run[2 + (k >> 1)] >> 4);
			y++;
			v += sv;
		}
	}
}

} // namespace sprites
