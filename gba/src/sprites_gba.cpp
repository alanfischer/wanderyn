// See sprites_gba.h.
#include "sprites_gba.h"

#include "gba.h"
#include "ground.h"
#include "render.h"

namespace gba_sprites {

uint32_t mask_cycles, draw_cycles;

namespace {

constexpr int max_shown = 100; // the game gives at most cast.h's max_visible, 100
constexpr int row_words = (renderer::width + 31) / 32; // a mask's row: a bit a column
constexpr int pool_words = 3072; // the frame's masks, 12 KB: 6 sprites the height of the screen
constexpr int fog_steps = 8;
constexpr int cached_sheets = 16;

const uint16_t * pal; // the map's colours, BGR555
int row_px = 2; // the screen's pixels down a row of the view: 2 when each row is shown twice

// The frame's sprites, the farthest first, and what the walk left open of each.
struct shown {
	const sprites::item * it; // the game's, which stay till the frame is drawn
	int leaf; // -1: on the screen (a held weapon), in no leaf
	sprites::placed at; // set when its leaf is reached
	int16_t x0, x1, y0, y1; // its cell on the frame, in columns and rows, clipped
	int mask; // its rows' first word in pool, or -1: not reached, not drawn
	// After its mask in pool: for each of its columns, the top row of the ground nearer than it
	// (ground.h's watch). From there down the ground hides it.
	const uint8_t * tops;
};
shown list[max_shown];
int count;
uint32_t pool[pool_words];
int pool_used;

// The leaf each sprite's point is in, by where it is: the props stay put, and the tree is slow to
// walk from the cartridge (150 us). Direct-mapped; emptied with each new map (set_palette).
struct spot {
	int32_t pos[3];
	int leaf; // -1: empty
};
constexpr int spots = 64;
spot spot_of[spots];

int leaf_at(const int32_t feet[3], int32_t up) {
	const int32_t p[3] = { feet[0], feet[1], feet[2] + up };
	return renderer::point_leaf(p);
}

int leaf_of(const int32_t feet[3]) {
	spot & s = spot_of[(uint32_t(feet[0] ^ feet[1] * 31 ^ feet[2] * 17) >> 16) % spots];
	if (s.leaf < 0 || s.pos[0] != feet[0] || s.pos[1] != feet[1] || s.pos[2] != feet[2]) {
		int l = leaf_at(feet, 16 << 16); // off the floor
		if (l == 0)
			l = leaf_at(feet, 48 << 16); // a thing sunk in the floor, or on a ledge's edge
		s = spot { { feet[0], feet[1], feet[2] }, l };
	}
	return s.leaf;
}

// The map's colour nearest r, g, b (5 bits each).
int nearest(int r, int g, int b) {
	int best = 0, best_d = INT32_MAX;
	for (int i = 0; i < 256; i++) {
		const int dr = (pal[i] & 31) - r, dg = ((pal[i] >> 5) & 31) - g, db = ((pal[i] >> 10) & 31) - b;
		const int d = 3 * dr * dr + 4 * dg * dg + 2 * db * db;
		if (d < best_d)
			best_d = d, best = i;
	}
	return best;
}

// RGB565 to 5 bits a channel.
inline void rgb_of(uint16_t c, int & r, int & g, int & b) {
	r = c >> 11;
	g = (c >> 6) & 31;
	b = c & 31;
}

// A sheet's colours as the map's, faded step / fog_steps into the fog: matching them takes 15,000
// cycles, so they are kept for the first sheets seen (sheet numbers aren't small: sprites.h gives
// each pack entry its own 16); out is used for the rest.
int slot_sheet[cached_sheets]; // -1: free
uint8_t index_of[cached_sheets][fog_steps + 1][16];
uint16_t made[cached_sheets]; // bit step: index_of[slot][step] is made

const uint8_t * colours_of(int sheet, int step, const sprites::sheet_info & info, uint8_t * out) {
	int slot = 0;
	while (slot < cached_sheets && slot_sheet[slot] != sheet && slot_sheet[slot] >= 0)
		slot++;
	const bool cached = slot < cached_sheets;
	if (cached) {
		if (slot_sheet[slot] < 0) {
			slot_sheet[slot] = sheet;
			made[slot] = 0;
		}
		if (made[slot] >> step & 1)
			return index_of[slot][step];
		out = index_of[slot][step];
	}
	const uint16_t fc = renderer::fog_colour();
	const int t = step * 256 / fog_steps;
	for (int i = 1; i < 16; i++) {
		int r, g, b;
		rgb_of(info.colours[i], r, g, b);
		r += ((fc & 31) - r) * t >> 8;
		g += (((fc >> 5) & 31) - g) * t >> 8;
		b += (((fc >> 10) & 31) - b) * t >> 8;
		out[i] = static_cast<uint8_t>(nearest(r, g, b));
	}
	if (cached)
		made[slot] |= static_cast<uint16_t>(1 << step);
	return out;
}

// A colour plus light, matched to the map's: through a table of 16 levels a channel, each entry
// matched the first time it is wanted.
uint8_t sum_index[4096];
uint32_t sum_made[4096 / 32];

int lit(uint16_t under, int r, int g, int b) {
	r += under & 31;
	g += (under >> 5) & 31;
	b += (under >> 10) & 31;
	r = (r > 31 ? 31 : r) >> 1;
	g = (g > 31 ? 31 : g) >> 1;
	b = (b > 31 ? 31 : b) >> 1;
	const int key = r << 8 | g << 4 | b;
	if (!(sum_made[key >> 5] >> (key & 31) & 1)) {
		sum_index[key] = static_cast<uint8_t>(nearest(2 * r + 1, 2 * g + 1, 2 * b + 1));
		sum_made[key >> 5] |= 1u << (key & 31);
	}
	return sum_index[key];
}

// Bits [a, b) of a mask's row.
void open(uint32_t * row, int a, int b) {
	while (a < b) {
		const int w = a >> 5, lo = a & 31, hi = b - (w << 5) < 32 ? b - (w << 5) : 32;
		row[w] |= (hi == 32 ? ~0u : (1u << hi) - 1) & ~((1u << lo) - 1);
		a = (w << 5) + hi;
	}
}

// The walk has reached leaf l: what it has left undrawn of each sprite there's cell is where the
// sprite can show.
void reached(int l) {
	const uint32_t t0 = gba::cycles();
	const int rows = renderer::view_rows();
	const sprites::screen to { nullptr, 0, 0, 0, 2, 2 }; // the frame's own columns and rows
	for (int k = 0; k < count; k++) {
		shown & s = list[k];
		if (s.leaf != l || s.mask >= 0)
			continue;
		if (!(s.it->sheet == sprites::spot_sheet ? sprites::place_spot(to, s.it->feet, s.it->radius, s.at)
		                                        : sprites::place(to, s.it->sheet, s.it->feet, s.at)))
			continue;
		const int64_t x0 = s.at.left >> 16, x1 = (s.at.left + s.at.cw + 0xFFFF) >> 16;
		const int64_t y0 = s.at.top >> 16, y1 = (s.at.top + s.at.ch + 0xFFFF) >> 16;
		s.x0 = static_cast<int16_t>(x0 < 0 ? 0 : x0 > renderer::width ? renderer::width : x0);
		s.x1 = static_cast<int16_t>(x1 > renderer::width ? renderer::width : x1 < 0 ? 0 : x1);
		s.y0 = static_cast<int16_t>(y0 < 0 ? 0 : y0 > rows ? rows : y0);
		s.y1 = static_cast<int16_t>(y1 > rows ? rows : y1 < 0 ? 0 : y1);
		const int words = (s.y1 - s.y0) * row_words, top_words = (s.x1 - s.x0 + 3) / 4;
		if (s.x0 >= s.x1 || s.y0 >= s.y1 || pool_used + words + top_words > pool_words)
			continue;
		s.mask = pool_used;
		uint8_t * tops = reinterpret_cast<uint8_t *>(pool + s.mask + words);
		renderer::ground::watch(s.at.z, tops, s.x0, s.x1);
		s.tops = tops;
		pool_used += words + top_words;
		for (int y = s.y0; y < s.y1; y++) {
			uint32_t * row = pool + s.mask + (y - s.y0) * row_words;
			for (int w = 0; w < row_words; w++)
				row[w] = 0;
			const uint8_t *rs, *re;
			const int n = renderer::open_runs(y, rs, re);
			for (int i = 0; i < n; i++) {
				const int a = rs[i] > s.x0 ? rs[i] : s.x0, b = re[i] < s.x1 ? re[i] : s.x1;
				if (a < b)
					open(row, a, b);
			}
		}
	}
	mask_cycles += gba::cycles() - t0;
}

void unwatch() {
	for (int k = 0; k < count; k++)
		if (list[k].leaf >= 0)
			renderer::watch_leaf(list[k].leaf, false);
	count = 0;
}

// Plotting into the frame, where the mask is open: the sheet's colour as the map's, or a fire's
// light added to what is there.
struct plot_base {
	uint16_t * fb;
	const uint32_t * mask;
	int y0;
	const uint8_t * tops; // shown's, from column x0
	int x0;
	uint16_t * col;
	int word;
	uint32_t bit;
	int top; // this column's
	void column(int x) {
		col = fb + x;
		word = x >> 5;
		bit = 1u << (x & 31);
		top = tops[x - x0];
	}
	bool open_at(int y) const { return y < top && (mask[(y - y0) * row_words + word] & bit); }
};
struct plot_opaque : plot_base {
	const uint8_t * index;
	void pixel(int y, int i) {
		if (open_at(y))
			col[y * renderer::width] = static_cast<uint16_t>(index[i] * 0x101);
	}
};
// A round spot (a bolt, a rock, a burst), its centre and radius place_spot's square's: each row's
// span in the circle, through the mask, in one colour or (a glow) its light added.
void draw_spot(const plot_base & base, const sprites::placed & at, int x0, int x1, int y0, int y1, int index, int r, int g,
    int b, bool glow) {
	const int cx = static_cast<int>((at.left + at.cw / 2) >> 16), cy = static_cast<int>((at.top + at.ch / 2) >> 16);
	const int rad = static_cast<int>(at.cw >> 17) > 1 ? static_cast<int>(at.cw >> 17) : 1;
	plot_base p = base;
	for (int y = y0; y < y1; y++) {
		const int dy = y - cy;
		int w = 0;
		while ((w + 1) * (w + 1) + dy * dy < rad * rad)
			w++;
		if (dy * dy >= rad * rad)
			continue;
		const int xa = cx - w > x0 ? cx - w : x0, xb = cx + w + 1 < x1 ? cx + w + 1 : x1;
		for (int x = xa; x < xb; x++) {
			p.column(x);
			if (!p.open_at(y))
				continue;
			uint16_t & o = p.col[y * renderer::width];
			o = static_cast<uint16_t>((glow ? lit(pal[o & 0xFF], r, g, b) : index) * 0x101);
		}
	}
}

// A sheet on the screen (a held weapon): nearer than everything, so with no mask.
struct plot_screen {
	uint16_t * fb;
	const uint8_t * index;
	uint16_t * col;
	void column(int x) { col = fb + x; }
	void pixel(int y, int i) { col[y * renderer::width] = static_cast<uint16_t>(index[i] * 0x101); }
};

// A sheet on the screen in the square at the view's right end, as tall as the view, as the
// calculator draws it (sprites.cpp's draw): square on the screen, so as many columns across as
// the screen's pixels down over two (a column is two pixels wide).
void draw_on_screen(uint16_t * fb, const sprites::item & it) {
	sprites::sheet_info info;
	const uint8_t * f = sprites::frame_of(it.sheet, it.column, it.dir);
	if (!f || !sprites::info_of(it.sheet, info))
		return;
	const int rows = renderer::view_rows(), across = rows * row_px / 2;
	const sprites::placed at { int64_t(renderer::width - across) << 16, 0, int64_t(across) << 16, int64_t(rows) << 16,
		renderer::near_plane };
	uint8_t scratch[16];
	plot_screen p { fb, colours_of(it.sheet, 0, info, scratch), nullptr };
	sprites::raster(f, info.cell, at, renderer::width - across, renderer::width, 0, rows, p);
}

struct plot_light : plot_base {
	int r[16], g[16], b[16];
	void pixel(int y, int i) {
		if (!open_at(y))
			return;
		uint16_t & p = col[y * renderer::width];
		p = static_cast<uint16_t>(lit(pal[p & 0xFF], r[i], g[i], b[i]) * 0x101);
	}
};

} // namespace

void ahead(const sprites::item * items, int n) {
	unwatch();
	pool_used = 0;
	renderer::leaf_reached = reached;
	for (int i = 0; i < n && count < max_shown; i++) {
		sprites::sheet_info info;
		if (items[i].sheet != sprites::spot_sheet && sprites::info_of(items[i].sheet, info) &&
		    (info.flags & sprites::flag_screen)) {
			list[count++] = shown { &items[i], -1, {}, 0, 0, 0, 0, -1, nullptr };
			continue;
		}
		const int leaf = leaf_of(items[i].feet);
		if (leaf <= 0)
			continue;
		list[count++] = shown { &items[i], leaf, {}, 0, 0, 0, 0, -1, nullptr };
		renderer::watch_leaf(leaf, true);
	}
}

void draw(uint16_t * fb) {
	const uint32_t t0 = gba::cycles();
	for (int k = 0; k < count; k++) { // the farthest first
		const shown & s = list[k];
		if (s.leaf < 0) { // the game gives it last
			draw_on_screen(fb, *s.it);
			continue;
		}
		if (s.it->sheet == sprites::spot_sheet) {
			if (s.mask < 0)
				continue;
			// Its colour into the fog: a glow's light fades toward nothing, scaled by its level.
			const int fog = renderer::fog_of(s.at.z);
			const uint16_t fc = renderer::fog_colour();
			int r, g, b;
			rgb_of(s.it->colour, r, g, b);
			if (s.it->glow) {
				const int keep = (256 - fog) * s.it->level >> 8;
				r = r * keep >> 8;
				g = g * keep >> 8;
				b = b * keep >> 8;
			} else {
				r += ((fc & 31) - r) * fog >> 8;
				g += (((fc >> 5) & 31) - g) * fog >> 8;
				b += (((fc >> 10) & 31) - b) * fog >> 8;
			}
			const plot_base base { fb, pool + s.mask, s.y0, s.tops, s.x0, nullptr, 0, 0, 0 };
			draw_spot(base, s.at, s.x0, s.x1, s.y0, s.y1, s.it->glow ? 0 : nearest(r, g, b), r, g, b, s.it->glow);
			continue;
		}
		sprites::sheet_info info;
		const uint8_t * f = sprites::frame_of(s.it->sheet, s.it->column, s.it->dir);
		if (s.mask < 0 || !f || !sprites::info_of(s.it->sheet, info))
			continue;
		const int step = (renderer::fog_of(s.at.z) * fog_steps + 128) >> 8;
		const plot_base base { fb, pool + s.mask, s.y0, s.tops, s.x0, nullptr, 0, 0, 0 };
		if (info.flags & sprites::flag_add) {
			plot_light p { base, {}, {}, {} };
			const int keep = 256 - step * 256 / fog_steps; // a fire's light fades in the fog
			for (int i = 0; i < 16; i++) {
				rgb_of(info.colours[i], p.r[i], p.g[i], p.b[i]);
				p.r[i] = p.r[i] * keep >> 8;
				p.g[i] = p.g[i] * keep >> 8;
				p.b[i] = p.b[i] * keep >> 8;
			}
			sprites::raster(f, info.cell, s.at, s.x0, s.x1, s.y0, s.y1, p);
		} else {
			uint8_t scratch[16];
			plot_opaque p { base, colours_of(s.it->sheet, step, info, scratch) };
			sprites::raster(f, info.cell, s.at, s.x0, s.x1, s.y0, s.y1, p);
		}
	}
	unwatch();
	draw_cycles += gba::cycles() - t0;
}

void set_row_px(int px) { row_px = px; }

void set_palette(const uint16_t * colours) {
	pal = colours;
	for (int & s : slot_sheet)
		s = -1;
	for (uint32_t & m : sum_made)
		m = 0;
	for (spot & s : spot_of)
		s.leaf = -1;
}

} // namespace gba_sprites
