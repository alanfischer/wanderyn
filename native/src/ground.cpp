// The ground, by columns (see ground.h).
//
// The ground is a grid of cells, each a height and a lit colour. It is marched front to back
// over lines of constant depth z, the same lines for every column: a line at depth z crosses
// the columns' rays at evenly spaced points, so each sample is two adds from the last. A
// sample's height projects to a row; each column keeps the highest row it has drawn (ybuf),
// and a sample higher than that draws the column up to its row in its colour. The ground
// hides itself that way, front to back, with no depth test.
//
// The BSP has drawn first, and its buildings win: the ground only fills pixels still 0, the
// index the converter keeps for "undrawn". (The buildings stand on the ground, so hardly a
// wall goes below it.) What is still 0 above the ground at the end is sky. With RENDER_DEPTH
// (the fx-CG50's build, C loops only), the ground also draws over a BSP pixel it is nearer than,
// by the depth the BSP left in renderer::zbuf: hills hide the buildings behind them.
//
// With GROUND_SMOOTH (the fx-CG50's build, C loops only), a sample is not its cell's flat height
// and colour: its height is blended from the four cells round it (bilinear, cell centre to cell
// centre), and its colour is one of those four, picked by an ordered dither, laid on the ground,
// on where the sample is between them. Colours are palette indices, so they are dithered rather than mixed.
//
// The view's vertical turn is a shear (the horizon moves up and down the screen) rather than a
// rotation, as in the BSP renderer when the map has ground: only then do upright things stay
// upright on screen, which a column renderer needs.
//
// Steps in depth grow with depth, z / step_div apart, at least min_dz; past the fog's end
// (the far plane) nothing draws. Each step's fog level picks its colormap row.

#include "ground.h"

#include <string.h>

#include "render.h"
#include "tables.h"

#if defined(__arm__)
#define EWRAM_BSS __attribute__((section(".ewram_bss")))
#define IWRAM_DATA __attribute__((section(".iwram_data")))
#define IWRAM_CODE __attribute__((section(".iwram"), noinline))
#define COLD __attribute__((section(".rom_text"), noinline))
#else
#define EWRAM_BSS
#define IWRAM_DATA
#define IWRAM_CODE __attribute__((noinline))
#define COLD
#endif

namespace renderer::ground {

draw_stats stats EWRAM_BSS;

namespace {

constexpr int max_steps = 160;
constexpr int first_z = 16; // map units: the nearest line
constexpr int min_dz = 4;
#ifndef GROUND_STEP_DIV
#define GROUND_STEP_DIV 16
#endif
constexpr int step_div = GROUND_STEP_DIV;
constexpr int ys_bits = 12; // a step's rows per map unit of height, fy / z, in Q12
constexpr int grid_shift = 9; // the GBA's grid is 512 cells a side (tools/ground.py), its margin too
#ifndef GROUND_PAIRS_Z
#define GROUND_PAIRS_Z 256
#endif
constexpr int pairs_z = GROUND_PAIRS_Z; // map units: from here on, one sample per pair of columns

// State, in EWRAM: IWRAM is kept for what the per-sample loop touches.
const map::ground * g EWRAM_BSS;
const uint16_t * cells EWRAM_BSS;
// The C lines' grid: shift (size = 1 << shift) and, off it, the sea (cell 0, which is sea: a
// grid without its margin, tools/ground.py's --ground-trim for the fx-CG50, has a rim of sea).
int shift EWRAM_BSS;
uint32_t sea EWRAM_BSS;
const uint8_t * base_row EWRAM_BSS; // colormap row at full light: a lit colour as it is
const uint8_t * fogmaps EWRAM_BSS;
int fog_levels EWRAM_BSS;
// The fog's numbers (map::fog), to give each step its level.
int32_t fog_g EWRAM_BSS, fog_c EWRAM_BSS, fog_end EWRAM_BSS;
int fog_bins EWRAM_BSS, fog_bin_bits EWRAM_BSS;
uint8_t fog_level_at_bin[65] EWRAM_BSS;

int vh EWRAM_BSS, fy EWRAM_BSS;
int num_steps EWRAM_BSS;
int32_t step_z[max_steps] EWRAM_BSS; // map units
int32_t step_ys[max_steps] EWRAM_BSS; // fy / z, Q12
const uint8_t * step_cmap[max_steps] EWRAM_BSS;

alignas(4) uint8_t ybuf[renderer::max_width] IWRAM_DATA; // per column, the top row of ground drawn so far

// The depths watched (map units), where each wants its columns of ybuf, and the order to keep
// them in.
struct watched {
	int32_t z;
	uint8_t * out;
	uint8_t x0, x1;
};
watched watches[max_watched] EWRAM_BSS;
uint8_t watch_order[max_watched] EWRAM_BSS;
int num_watched EWRAM_BSS;

// Keeps ybuf for each watched depth from next on that is under z: the ground nearer than it.
COLD int keep_tops(int next, int32_t z) {
	for (; next < num_watched && watches[watch_order[next]].z <= z; next++) {
		const watched & w = watches[watch_order[next]];
		memcpy(w.out, ybuf + w.x0, w.x1 - w.x0);
	}
	return next;
}

COLD int fog_level_at(int32_t z) {
	if (!fog_end)
		return 0;
	int32_t v = fog_g / z - fog_c;
	int b = v >> fog_bin_bits;
	return fog_level_at_bin[b < 0 ? 0 : b > fog_bins ? fog_bins : b];
}

#if defined(__arm__)
// On the GBA the two lines are ARM (ground_arm.s): the same pixels as the C below.
#define GROUND_ARM 1
#endif
#define LINE_CODE IWRAM_CODE

// What ground_arm.s's loops take; laid out as it reads them.
struct line_args {
	renderer::pixel * fb;
	int32_t u, v, du, dv, a, b;
	const uint8_t * cmap;
	const uint16_t * grid;
	uint8_t * ybuf;
};
#if defined(RENDER_DEPTH) && defined(GROUND_ARM)
#error "RENDER_DEPTH is in the C ground loops only"
#endif

#if defined(GROUND_SMOOTH) && defined(GROUND_ARM)
#error "GROUND_SMOOTH is in the C ground loops only"
#endif

#ifndef GROUND_ARM
// The grid as the C lines read it, in locals: stores to the frame and ybuf could alias the
// globals.
struct grid_ref {
	const uint16_t * cells;
	int shift;
	unsigned size;
	uint32_t sea;
};
inline grid_ref grid_now() { return { cells, shift, 1u << shift, sea }; }

// The cell at col, row; off the grid, the sea.
inline uint32_t cell_at(const grid_ref & G, int32_t col, int32_t row) {
	return static_cast<unsigned>(col) < G.size && static_cast<unsigned>(row) < G.size ? G.cells[(row << G.shift) + col]
	                                                                                    : G.sea;
}

#ifdef GROUND_SMOOTH
// An 8x8 ordered dither, thresholds in 1/256 of a cell, laid on the ground itself (eight to a
// cell each way) so that it stays put as the view moves.
constexpr uint8_t dither[8][8] = {
	{ 2, 130, 34, 162, 10, 138, 42, 170 },
	{ 194, 66, 226, 98, 202, 74, 234, 106 },
	{ 50, 178, 18, 146, 58, 186, 26, 154 },
	{ 242, 114, 210, 82, 250, 122, 218, 90 },
	{ 14, 142, 46, 174, 6, 134, 38, 166 },
	{ 206, 78, 238, 110, 198, 70, 230, 102 },
	{ 62, 190, 30, 158, 54, 182, 22, 150 },
	{ 254, 126, 222, 94, 246, 118, 214, 86 },
};
#endif

// The sample at u, v (cells, Q16): the row it projects to (a - h * b, Q12, as line() has them),
// and its colour byte (a palette index before the colormap). With GROUND_SMOOTH, the height is
// blended from the four cells round the sample and the colour dithered between them.
inline int32_t sample(const grid_ref & G, int32_t u, int32_t v, int32_t a, int32_t b, uint32_t & colour) {
#ifdef GROUND_SMOOTH
	u -= 0x8000; // cell centres
	v -= 0x8000;
	const int32_t col = u >> 16, row = v >> 16;
	const int32_t fu = (u >> 8) & 0xFF, fv = (v >> 8) & 0xFF;
	uint32_t c00, c10, c01, c11;
	if (static_cast<unsigned>(col) < G.size - 1 && static_cast<unsigned>(row) < G.size - 1) {
		const uint16_t * p = G.cells + (row << G.shift) + col;
		c00 = p[0];
		c10 = p[1];
		c01 = p[G.size];
		c11 = p[G.size + 1];
	} else {
		c00 = cell_at(G, col, row);
		c10 = cell_at(G, col + 1, row);
		c01 = cell_at(G, col, row + 1);
		c11 = cell_at(G, col + 1, row + 1);
	}
	// Bilinear, in 1/256 of a height step each way: Q16, then Q4.
	const int32_t h00 = static_cast<int32_t>(c00 >> 8), h01 = static_cast<int32_t>(c01 >> 8);
	const int32_t h0 = (h00 << 8) + (static_cast<int32_t>(c10 >> 8) - h00) * fu;
	const int32_t h1 = (h01 << 8) + (static_cast<int32_t>(c11 >> 8) - h01) * fu;
	const int32_t h4 = ((h0 << 8) + (h1 - h0) * fv) >> 12;
	const int du = (u >> 13) & 7, dv = (v >> 13) & 7;
	const bool right = fu > dither[dv][du];
	const bool down = fv > dither[du ^ 5][dv ^ 3];
	colour = (down ? (right ? c11 : c01) : (right ? c10 : c00)) & 0xFF;
	return (a - ((h4 * b) >> 4)) >> ys_bits;
#else
	const uint32_t cell = cell_at(G, u >> 16, v >> 16);
	colour = cell & 0xFF;
	return (a - static_cast<int32_t>(cell >> 8) * b) >> ys_bits;
#endif
}
#endif

#ifdef RENDER_DEPTH
uint16_t line_depth; // this line's depth, renderer::depth_k / z

// A pixel this line reaches, above its column's ground so far: undrawn, or the BSP's (the ground
// only draws on maps with ground, where the BSP keeps depth). The ground draws if it is undrawn
// or the ground is nearer (depth, this line's), and then keeps its own depth, for a later pair of
// columns that comes back over it and for the sprites drawn over the frame.
inline void put(renderer::pixel * fb, renderer::pixel * p, renderer::pixel c, uint16_t depth) {
	uint16_t & d = renderer::zbuf[p - fb];
	if (*p == 0 || d < depth) {
		*p = c;
		d = depth;
	}
}
#endif

extern "C" void ground_line_arm(const line_args * L);
extern "C" void ground_pairs_arm(const line_args * L);

#ifndef GROUND_ARM
// One line of constant depth across the columns. u, v: the first column's sample, in cells,
// Q16; du, dv a column's step. a - h * b is the row of height byte h, Q12.
LINE_CODE void line(
    renderer::pixel * fb, int32_t u, int32_t v, int32_t du, int32_t dv, int32_t a, int32_t b, const uint8_t * cmap) {
	const grid_ref G = grid_now();
#ifdef RENDER_DEPTH
	const uint16_t depth = line_depth;
#endif
	for (int x = 0; x < renderer::width; x++, u += du, v += dv) {
		uint32_t colour;
		int32_t y = sample(G, u, v, a, b, colour);
		int top = ybuf[x];
		if (y >= top)
			continue;
		if (y < 0)
			y = 0;
		const renderer::pixel c = renderer::pixel_of(cmap[colour]);
		renderer::pixel * p = fb + top * renderer::width + x;
		for (int n = top - y; n > 0; n--) {
			p -= renderer::width;
#ifdef RENDER_DEPTH
			put(fb, p, c, depth);
#else
			if (*p == 0)
				*p = c;
#endif
		}
		ybuf[x] = static_cast<uint8_t>(y);
	}
}

// A line far off, where a column is a small part of a cell: one sample for each pair of
// columns, at the pair's middle (u, v there; du, dv a pair's step), drawn two columns at a time
// (a word of 16-bit pixels, or a halfword of bytes). The pair draws from the lower of its two
// tops: the other column is drawn there already, and the test for 0 keeps it.
#ifdef RENDER_WIDE
typedef uint16_t __attribute__((may_alias)) pair_alias;
#else
typedef uint32_t __attribute__((may_alias)) pair_alias;
#endif
constexpr int pixel_bits = 8 * sizeof(renderer::pixel);
constexpr uint32_t first_mask = (1u << pixel_bits) - 1, second_mask = first_mask << pixel_bits;
LINE_CODE void line_pairs(
    renderer::pixel * fb, int32_t u, int32_t v, int32_t du, int32_t dv, int32_t a, int32_t b, const uint8_t * cmap) {
	const grid_ref G = grid_now();
#ifdef RENDER_DEPTH
	const uint16_t depth = line_depth;
#endif
	for (int x = 0; x < renderer::width; x += 2, u += du, v += dv) {
		uint32_t colour;
		int32_t y = sample(G, u, v, a, b, colour);
		int t0 = ybuf[x], t1 = ybuf[x + 1];
		int top = t0 > t1 ? t0 : t1;
		if (y >= top)
			continue;
		if (y < 0)
			y = 0;
		const renderer::pixel c1 = renderer::pixel_of(cmap[colour]);
		const uint32_t c = c1 | static_cast<uint32_t>(c1) << pixel_bits;
#ifdef RENDER_DEPTH
		// Rows [lo, top) are ground already in the column whose top is lo: only the other column
		// draws there. Rows [y, lo) are open in both.
		const int lo = t0 < t1 ? t0 : t1;
		if (t0 != t1) {
			renderer::pixel * q = fb + top * renderer::width + x + (t0 > t1 ? 0 : 1);
			for (int n = top - (y > lo ? y : lo); n > 0; n--) {
				q -= renderer::width;
				put(fb, q, c1, depth);
			}
		}
		renderer::pixel * q = fb + lo * renderer::width + x;
		for (int n = lo - y; n > 0; n--) {
			q -= renderer::width;
			if (*reinterpret_cast<pair_alias *>(q) == 0) {
				*reinterpret_cast<pair_alias *>(q) = static_cast<pair_alias>(c);
			} else {
				put(fb, q, c1, depth);
				put(fb, q + 1, c1, depth);
			}
		}
#else
		pair_alias * p = reinterpret_cast<pair_alias *>(fb + top * renderer::width + x);
		for (int n = top - y; n > 0; n--) {
			p -= renderer::width / 2;
			uint32_t w = *p;
			if (w == 0)
				*p = static_cast<pair_alias>(c);
			else if ((w & first_mask) == 0)
				*p = static_cast<pair_alias>(w | (c & first_mask));
			else if ((w >> pixel_bits) == 0)
				*p = static_cast<pair_alias>(w | (c & second_mask));
		}
#endif
		if (y < t0)
			ybuf[x] = static_cast<uint8_t>(y);
		if (y < t1)
			ybuf[x + 1] = static_cast<uint8_t>(y);
	}
}

#endif

// The sky: whatever is still undrawn above each column's ground, from row top down. (Above
// top no column has ground, and render.cpp fills the sky there from its undrawn runs.)
IWRAM_CODE void sky(renderer::pixel * fb, uint32_t c, int top) { // c: a pixel, renderer::pixel_of
	for (int x = 0; x < renderer::width; x++) {
		renderer::pixel * p = fb + top * renderer::width + x;
		for (int y = ybuf[x] - top; y > 0; y--, p += renderer::width)
			if (*p == 0)
				*p = static_cast<renderer::pixel>(c);
	}
}

// The water round the island's 256 cells a side (tools/ground.py): 128 cells on the GBA's grid,
// none on a grid trimmed for the fx-CG50.
inline int margin_cells() { return g->size > 256 ? (g->size - 256) / 2 : 0; }

inline int32_t mul_shift(int32_t a, int32_t b, int s) {
	return static_cast<int32_t>((static_cast<int64_t>(a) * b) >> s);
}

} // namespace

COLD bool init(const map::header * hdr, const uint8_t * blob) {
	g = nullptr;
	if (!hdr->sec[map::sec_ground].count)
		return true;
	g = reinterpret_cast<const map::ground *>(blob + hdr->sec[map::sec_ground].offset);
#ifdef GROUND_ARM
	if (g->size != 1 << grid_shift || g->shift != grid_shift)
		return false; // ground_arm.s reads a 512-cell grid, its margin taking every ray
#else
	if (g->shift > 15 || g->size != 1 << g->shift)
		return false;
#endif
	cells = g->cells;
	shift = g->shift;
	sea = cells[0];
	base_row = blob + hdr->sec[map::sec_colormap].offset + (map::light_levels - 1) * 256;
	fog_end = 0;
	fog_levels = 0;
	if (hdr->sec[map::sec_fog].count) {
		const map::fog & f = *reinterpret_cast<const map::fog *>(blob + hdr->sec[map::sec_fog].offset);
		fogmaps = blob + hdr->sec[map::sec_fogmaps].offset;
		fog_levels = f.levels;
		fog_g = f.g;
		fog_c = f.c;
		fog_end = f.end >> 16;
		fog_bins = f.bins > 64 ? 64 : f.bins;
		fog_bin_bits = f.bin_bits;
		memcpy(fog_level_at_bin, f.level, fog_bins + 1);
	}
	set_view(renderer::max_rows, 120);
	return true;
}

bool present() { return g != nullptr; }

COLD void set_view(int rows, int focal) {
	vh = rows;
	fy = focal;
	if (!g)
		return;
	// Without fog, as far as the margin of water lets a ray go; with no margin (off the grid is
	// the sea), as far as the grid is wide.
	int32_t margin = (g->cell >> 16) * margin_cells();
	int32_t far = fog_end ? fog_end : (margin ? margin : (g->cell >> 16) * g->size) * 2 / 3;
	int n = 0;
	for (int32_t z = first_z; z < far && n < max_steps; n++) {
		int level = fog_level_at(z);
		if (fog_levels && level >= fog_levels)
			break; // all fog: the sky's colour is the fog's
		step_z[n] = z;
		step_ys[n] = (fy << ys_bits) / z;
		step_cmap[n] = level ? fogmaps + ((level - 1) * map::light_levels + map::light_levels - 1) * 256 : base_row;
		int dz = z / step_div;
		z += dz < min_dz ? min_dz : dz;
	}
	num_steps = n;
}

uint8_t sky_index() { return g ? g->sky : 0; }

// A cell short of the depth: the cells are drawn flat, but things stand on the smooth floor
// the walk traces, which the cell they stand in, or the next, can be higher than.
COLD bool watch(int32_t z, uint8_t * out, int x0, int x1) {
	memset(out, renderer::max_rows, x1 - x0); // until draw, if it runs: nothing hides
	if (num_watched == max_watched)
		return false;
	watches[num_watched++] = watched { (z >> 16) - (g ? g->cell >> 16 : 0), out, static_cast<uint8_t>(x0),
		                               static_cast<uint8_t>(x1) };
	return true;
}

COLD void unwatch() { num_watched = 0; }

COLD int draw(renderer::pixel * fb, const int32_t cam[3], int yaw, int cy) {
	stats = draw_stats {};
	if (!g)
		return 0;
	memset(ybuf, vh, sizeof ybuf);
	// The watched depths, nearest first (a few: insertion), each kept before the first line at
	// or past it.
	for (int k = 0; k < num_watched; k++) {
		int j = k;
		for (; j > 0 && watches[watch_order[j - 1]].z > watches[k].z; j--)
			watch_order[j] = watch_order[j - 1];
		watch_order[j] = static_cast<uint8_t>(k);
	}
	int next = 0;
	int32_t fx = sin_q14[(yaw & 1023) + 256], fyw = sin_q14[yaw & 1023]; // forward, Q14
	int32_t rx = fyw, ry = -fx; // right, as render.cpp's camera
	// The camera in cells, Q16, kept over the island (inside the margin of water), where every
	// ray to the far plane stays on the grid.
	const int32_t lo = margin_cells() << 16, hi = (g->size - margin_cells()) << 16;
	int32_t cu = static_cast<int32_t>((static_cast<int64_t>(cam[0] - g->corner[0]) * g->inv_cell) >> 24);
	int32_t cv = static_cast<int32_t>((static_cast<int64_t>(cam[1] - g->corner[1]) * g->inv_cell) >> 24);
	cu = cu < lo ? lo : cu > hi ? hi : cu;
	cv = cv < lo ? lo : cv > hi ? hi : cv;
	// A Q14 direction times z (map units) is Q14 map units; times inv_cell (Q24) and >> 22: Q16
	// cells. icx is a column's share: one over the view's half width (60 columns at 120).
	const int32_t ic = g->inv_cell, icx = g->inv_cell / (renderer::width / 2);
	int32_t eye = (cam[2] - g->base) >> 16; // map units above height 0
	int32_t hstep = g->step >> 16;
	for (int i = 0; i < num_steps; i++) {
		int32_t z = step_z[i], ys = step_ys[i];
		if (next < num_watched)
			next = keep_tops(next, z);
		// Column x looks along forward + right (x + 1/2 - width / 2) / (width / 2).
		int32_t du = mul_shift(z * rx, icx, 22), dv = mul_shift(z * ry, icx, 22);
		int32_t u = cu + mul_shift(z * (fx - rx), ic, 22) + du / 2;
		int32_t v = cv + mul_shift(z * (fyw - ry), ic, 22) + dv / 2;
		int32_t a = (cy << ys_bits) + eye * ys;
#ifdef RENDER_DEPTH
		line_depth = static_cast<uint16_t>(renderer::depth_k / z);
#endif
#ifdef GROUND_ARM
		line_args L = { fb, u, v, du, dv, a, hstep * ys, step_cmap[i], cells, ybuf };
		if (z < pairs_z)
			ground_line_arm(&L);
		else {
			L.u += du / 2;
			L.v += dv / 2;
			L.du *= 2;
			L.dv *= 2;
			ground_pairs_arm(&L);
		}
#else
		if (z < pairs_z)
			line(fb, u, v, du, dv, a, hstep * ys, step_cmap[i]);
		else
			line_pairs(fb, u + du / 2, v + dv / 2, 2 * du, 2 * dv, a, hstep * ys, step_cmap[i]);
#endif
	}
	keep_tops(next, INT32_MAX); // past the last line: all the ground is nearer
	stats.steps = num_steps;
	int top = vh;
	for (int x = 0; x < renderer::width; x++)
		if (ybuf[x] < top)
			top = ybuf[x];
	sky(fb, g->sky | g->sky << (8 * sizeof(renderer::pixel) - 8), top);
	return top;
}

} // namespace renderer::ground
