// See sprites_gba.h. The OBJs are worked out into copies of OAM and the OBJ palettes, and a list
// of tile copies out of the cartridge, which commit() hands over by DMA in the vertical blank.
#include "sprites_gba.h"

#include "gba.h"
#include "render.h"

namespace obj {
namespace {

constexpr int max_tiles = 512, max_objs = 128, max_matrices = 32, banks = 16;
constexpr int max_shown = 64; // sprites a frame (the game's are cast.h's max_visible, 51)
constexpr int fog_steps = 8; // fog levels a sheet's palette can have

// A frame as sprites.py --gba lays it out: its sizes, largest first, each some pieces, each an OBJ.
struct size {
	uint8_t cell; // pixels across the cell at this size
	uint8_t first, pieces;
	uint8_t pad;
};
struct piece {
	uint8_t code; // shape << 2 | size
	uint8_t w, h; // the OBJ, in pixels
	uint8_t pad;
	int16_t x0, y0; // its top left, in the cell at this size
	uint32_t tiles; // from the frame's start: w h / 64 tiles, row after row
};
static_assert(sizeof(size) == 4 && sizeof(piece) == 12, "");

uint16_t oam[max_objs * 4];
uint16_t palettes[banks * 16];
struct copy {
	const uint8_t * from;
	uint16_t tile, tiles;
};
copy copies[max_objs];
int num_copies, tiles_used;

int32_t matrix_pa[max_matrices], matrix_pd[max_matrices];
int num_matrices;

struct bank {
	int sheet, fog; // fog in steps of 256 / fog_steps
};
bank bank_of[banks];
int num_banks;

// The leaf each sprite's point is in, by where it is: the props stay put, and the tree is slow to
// walk from the cartridge (150 us). Direct-mapped; emptied when the map changes (show_view).
struct spot {
	int32_t pos[3];
	int leaf; // -1: empty
};
constexpr int spots = 64;
spot spot_of[spots];

int leaf_of(const int32_t feet[3]) {
	spot & s = spot_of[(uint32_t(feet[0] ^ feet[1] * 31 ^ feet[2] * 17) >> 16) % spots];
	if (s.leaf < 0 || s.pos[0] != feet[0] || s.pos[1] != feet[1] || s.pos[2] != feet[2]) {
		const int32_t above[3] = { feet[0], feet[1], feet[2] + (16 << 16) }; // off the floor
		s = spot { { feet[0], feet[1], feet[2] }, renderer::point_leaf(above) };
	}
	return s.leaf;
}

// a + (b - a) t / 256, on BGR555.
uint16_t mix(uint16_t a, uint16_t b, int t) {
	int out = 0;
	for (int sh = 0; sh < 15; sh += 5) {
		const int x = (a >> sh) & 31, y = (b >> sh) & 31;
		out |= (x + ((y - x) * t >> 8)) << sh;
	}
	return static_cast<uint16_t>(out);
}

int add_bank(int sheet, int fog, const sprites::sheet_info & info) {
	const int b = num_banks++;
	bank_of[b] = bank { sheet, fog };
	const int t = fog * 256 / fog_steps;
	const uint16_t to = info.flags & sprites::flag_add ? 0 : renderer::fog_colour(); // light fades to nothing
	for (int i = 0; i < 16; i++)
		palettes[b * 16 + i] = mix(info.colours[i], to, t);
	return b;
}

// The palette for sheet at fog: its own if there is one, a new one if there's room, else the
// sheet's nearest fog's. -1 if the sheet has none (more than 16 sheets shown).
int palette_for(int sheet, int fog, const sprites::sheet_info & info) {
	int best = -1;
	for (int b = 0; b < num_banks; b++)
		if (bank_of[b].sheet == sheet) {
			if (bank_of[b].fog == fog)
				return b;
			const int d = bank_of[b].fog - fog, bd = best < 0 ? 99 : bank_of[best].fog - fog;
			if (d * d < bd * bd)
				best = b;
		}
	return num_banks < banks ? add_bank(sheet, fog, info) : best;
}

// The matrix that scales by pa across and pd down (8.8 texels a pixel), or the nearest made.
int matrix_for(int32_t pa, int32_t pd) {
	int best = 0;
	int32_t best_d = INT32_MAX;
	for (int m = 0; m < num_matrices; m++) {
		const int32_t d = (pa > matrix_pa[m] ? pa - matrix_pa[m] : matrix_pa[m] - pa) +
		                  (pd > matrix_pd[m] ? pd - matrix_pd[m] : matrix_pd[m] - pd);
		if (d < best_d)
			best_d = d, best = m;
	}
	if (best_d == 0 || num_matrices == max_matrices)
		return best;
	const int m = num_matrices++;
	matrix_pa[m] = pa;
	matrix_pd[m] = pd;
	uint16_t * p = oam + m * 16 + 3; // pa, pb, pc, pd: the fourth halfword of four OAM entries
	p[0] = static_cast<uint16_t>(pa);
	p[4] = 0;
	p[8] = 0;
	p[12] = static_cast<uint16_t>(pd);
	return m;
}

// Where a piece's tiles are in VRAM, if they're there already: the first tile, else -1.
int copied(const uint8_t * from) {
	for (int i = 0; i < num_copies; i++)
		if (copies[i].from == from)
			return copies[i].tile;
	return -1;
}

// The first tile of a piece in VRAM, copying it there (tiles_fit has said it fits).
int tiles_for(const uint8_t * f, const piece & p) {
	const uint8_t * from = f + p.tiles;
	if (const int t = copied(from); t >= 0)
		return t;
	const int n = p.w * p.h / 64;
	copies[num_copies++] = copy { from, static_cast<uint16_t>(tiles_used), static_cast<uint16_t>(n) };
	tiles_used += n;
	return tiles_used - n;
}

// Whether size z's pieces fit in the tiles and OBJs left, with objs OBJs used.
bool fits(const uint8_t * f, const size & z, const piece * pieces, int objs) {
	int tiles = 0, new_copies = 0;
	for (int k = z.first; k < z.first + z.pieces; k++)
		if (copied(f + pieces[k].tiles) < 0)
			tiles += pieces[k].w * pieces[k].h / 64, new_copies++;
	return objs + z.pieces <= max_objs && tiles_used + tiles <= max_tiles && num_copies + new_copies <= max_objs;
}

} // namespace

void prepare(const sprites::item * items, int n) {
	for (int i = 0; i < max_objs; i++)
		oam[i * 4] = 0x200; // hidden
	num_copies = tiles_used = num_matrices = num_banks = 0;

	const int rows = renderer::view_rows();
	const int bottom = rows == renderer::max_rows / 2 ? renderer::max_rows : rows; // HALF: rows shown twice
	const sprites::screen to { nullptr, 0, 0, 0, 2, rows == renderer::max_rows / 2 ? 4 : 2 };

	// The sprites that may show, nearest first, and where (in EWRAM: too big for the stack).
	struct shown {
		const sprites::item * it;
		sprites::placed at;
		int fog;
	};
	static shown near[max_shown];
	int count = 0;
	for (int i = n - 1; i >= 0 && count < max_shown; i--) {
		const sprites::item & it = items[i];
		sprites::placed at;
		if (!sprites::place(to, it.sheet, it.feet, at) || at.cw >= (int64_t(1) << 31))
			continue;
		if (at.left >= 240 << 16 || at.left + at.cw <= 0 || at.top >= bottom << 16 || at.top + at.ch <= 0)
			continue; // off the screen (its pieces are all in its cell)
		if (!renderer::leaf_in_view(leaf_of(it.feet)))
			continue;
		near[count++] = shown { &it, at, (renderer::fog_of(at.z) * fog_steps + 128) >> 8 };
	}
	// A palette for every sheet shown first, at its nearest's fog; then the rest as they come.
	for (int i = 0; i < count && num_banks < banks; i++) {
		const int sheet = near[i].it->sheet;
		bool has = false;
		for (int b = 0; b < num_banks; b++)
			has |= bank_of[b].sheet == sheet;
		sprites::sheet_info info;
		if (!has && sprites::info_of(sheet, info))
			add_bank(sheet, near[i].fog, info);
	}

	int objs = 0;
	for (int i = 0; i < count && objs < max_objs; i++) {
		const sprites::item & it = *near[i].it;
		const sprites::placed & at = near[i].at;
		sprites::sheet_info info;
		const uint8_t * f = sprites::frame_of(it.sheet, it.column, it.dir);
		if (!f || !sprites::info_of(it.sheet, info) || !(info.flags & sprites::flag_obj))
			continue;
		const int pal = palette_for(it.sheet, near[i].fog, info);
		if (pal < 0)
			continue;

		// The size nearest the sprite's on the screen, or a smaller one if its pieces don't fit.
		const int num_sizes = f[0];
		const size * sizes = reinterpret_cast<const size *>(f + 4);
		const piece * pieces = reinterpret_cast<const piece *>(sizes + num_sizes);
		int k = 0;
		while (k + 1 < num_sizes && int64_t(sizes[k + 1].cell) * 181 << 16 >= at.cw * 128) // cell >= cw / sqrt 2
			k++;
		while (k < num_sizes && !fits(f, sizes[k], pieces, objs))
			k++;
		if (k == num_sizes)
			continue;
		const size & z = sizes[k];

		// The scale, the same for each piece: 8.8 texels a pixel (32-bit divisions: the cell is
		// under 128, the size under 2^31); and Q16 pixels a texel, for where the pieces go.
		const uint32_t cw = static_cast<uint32_t>(at.cw), ch = static_cast<uint32_t>(at.ch);
		const int32_t pa = static_cast<int32_t>((uint32_t(z.cell) << 24) / cw);
		const int32_t pd = static_cast<int32_t>((uint32_t(z.cell) << 24) / ch);
		const int64_t su = cw / z.cell, sv = ch / z.cell;
		const bool twice = pa < 256 || pd < 256; // scaled up: a box twice the OBJ's size
		const bool fire = info.flags & sprites::flag_add;
		int m = -1;
		for (int q = z.first; q < z.first + z.pieces; q++) {
			const piece & p = pieces[q];
			// The piece's middle on the screen, and its box.
			const int64_t cx = at.left + ((2 * p.x0 + p.w) * su >> 1);
			const int64_t cy = at.top + ((2 * p.y0 + p.h) * sv >> 1);
			const int bw = twice ? 2 * p.w : p.w, bh = twice ? 2 * p.h : p.h;
			const int x = static_cast<int>((cx + 0x8000) >> 16) - bw / 2;
			const int y = static_cast<int>((cy + 0x8000) >> 16) - bh / 2;
			if (x >= 240 || x + bw <= 0 || y >= bottom || y + bh <= 0)
				continue;
			if (y < 0 && (y & 255) < 160)
				continue; // its y, 8 bits, would wrap it onto the screen's bottom rows too
			if (m < 0)
				m = matrix_for(pa < 1 ? 1 : pa, pd < 1 ? 1 : pd);
			const int tile = tiles_for(f, p);
			uint16_t * o = oam + objs++ * 4;
			o[0] = static_cast<uint16_t>((y & 255) | 0x100 | (twice ? 0x200 : 0) | (fire ? 0x400 : 0) | (p.code >> 2) << 14);
			o[1] = static_cast<uint16_t>((x & 511) | m << 9 | (p.code & 3) << 14);
			o[2] = static_cast<uint16_t>((512 + tile) | pal << 12);
		}
	}
}

void commit() {
	for (int i = 0; i < num_copies; i++)
		gba::copy_words(OBJ_TILES + copies[i].tile * 8, copies[i].from, copies[i].tiles * 8u);
	if (num_banks)
		gba::copy_words(OBJ_PALETTE, palettes, num_banks * 8u); // (a count of 0 would be 16K)
	gba::copy_words(OAM, oam, sizeof oam / 4);
}

void show_view(int screen_rows) {
	for (spot & s : spot_of)
		s.leaf = -1; // perhaps another map
	REG_WIN0H = 240; // window 0: the whole width, down to the bar
	REG_WIN0V = static_cast<uint16_t>(screen_rows);
	REG_WININ = 0x34; // in it: the frame, the OBJs, the blend
	REG_WINOUT = 0x04; // outside: the frame alone
	REG_BLDCNT = 0x2440; // semi-transparent OBJs blend over the frame or the backdrop...
	REG_BLDALPHA = 0x1010; // ...each at 16/16: added
}

} // namespace obj
