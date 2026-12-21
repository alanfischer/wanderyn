// See cg50.h. The renderer's 120- or 240-column frame scaled onto the calculator's screen, each
// view keeping the picture square, then the sprites at the screen's own resolution over it
// (sprites.cpp, tested against the renderer's depth: RENDER_DEPTH).
#include "cg50.h"

#include <string.h>

#include "render.h"
#include "sprites.h"

namespace cg50 {
namespace {

// A view and how the frame lands on the screen. Every view keeps the picture square on screen:
// the renderer's horizontal focal length is half its columns, so focal = columns / 2 * xscale /
// yscale, and the renderer also needs 240 / focal to be a whole even number (its ky), so focal is
// 120 or 60. SHARP, the default, needs RENDER_WIDE.
struct screen_view {
	platform::view v;
	int xscale2; // screen pixels per column, times two (3: 240 columns over 360 pixels)
	int yscale2; // screen pixels per row, times two (3: each row 1.5 pixels tall)
};
constexpr screen_view views[] = {
	{ { 148, 120, 240, "SHARP" }, 3, 3 }, // F5: 360 x 222, columns and rows alternately 1 and 2 pixels: twice BIG's pixels
	{ { 148, 120, 120, "BIG" }, 6, 3 }, // F1: 360 x 222, rows alternately 1 and 2 pixels tall
	{ { 160, 120, 120, "GBA" }, 4, 2 }, // F2: 240 x 160: the GBA's full view, pixel for pixel
	{ { 74, 60, 120, "FAST" }, 6, 6 }, // F3: 360 x 222 in 3 x 3 blocks: a quarter of BIG's pixels
};
constexpr int num_views = sizeof views / sizeof views[0];
static_assert(renderer::max_width == 240, "SHARP's 240 columns need RENDER_WIDE");
int view_now = 0;

// The renderer's frame: the view's columns by its rows, a palette index a pixel.
renderer::pixel fb[renderer::max_cells];
uint32_t rgb2[256]; // the map's palette as RGB565, each colour twice: two pixels in one store

// The map's BGR555 (the GBA's) to RGB565.
uint16_t to_rgb565(uint16_t c) {
	uint32_t r = c & 31, g = (c >> 5) & 31, b = (c >> 10) & 31;
	return static_cast<uint16_t>(r << 11 | g << 6 | (g >> 4) << 5 | b);
}

struct placement {
	int x0, y0, w, h;
};
constexpr bool even_edges() {
	for (const screen_view & v : views)
		if ((screen_w - v.v.columns * v.xscale2 / 2) / 2 % 2 || v.v.columns % 4)
			return false;
	return screen_w % 2 == 0;
}
static_assert(even_edges(), "blit writes words: each view's left edge must be even, its columns in fours");
placement place(const screen_view & v) {
	int w = v.v.columns * v.xscale2 / 2, h = v.v.rows * v.yscale2 / 2;
	return placement { (screen_w - w) / 2, (screen_h - h) / 2, w, h };
}

// Two pixels as one 32-bit store: first at the lower address.
inline uint32_t two(uint32_t first, uint32_t second) {
#if __BYTE_ORDER__ == __ORDER_BIG_ENDIAN__
	return first << 16 | second;
#else
	return second << 16 | first;
#endif
}
typedef uint32_t __attribute__((may_alias)) word_alias;

// The renderer's frame onto the screen, scaled; black around it. The border is redrawn every
// frame because the screen may flip between VRAMs. The image is written a word (two pixels) at a
// time: the VRAM is word aligned, and so is each view's left edge (an even x0, screen_w even).
void blit(uint16_t * out_vram) {
	const screen_view & v = views[view_now];
	const placement p = place(v);
	memset(out_vram, 0, p.y0 * screen_w * sizeof(uint16_t));
	memset(out_vram + (p.y0 + p.h) * screen_w, 0, (screen_h - p.y0 - p.h) * screen_w * sizeof(uint16_t));
	int prev = -1;
	for (int dy = 0; dy < p.h; dy++) {
		uint16_t * row = out_vram + (p.y0 + dy) * screen_w;
		memset(row, 0, p.x0 * sizeof(uint16_t));
		memset(row + p.x0 + p.w, 0, (screen_w - p.x0 - p.w) * sizeof(uint16_t));
		uint16_t * out = row + p.x0;
		int sr = dy * 2 / v.yscale2;
		if (sr == prev) { // the same source row again: copy the one just drawn
			memcpy(out, out - screen_w, p.w * sizeof(uint16_t));
			continue;
		}
		prev = sr;
		const renderer::pixel * in = fb + sr * renderer::width;
		word_alias * w = reinterpret_cast<word_alias *>(out);
		if (v.xscale2 == 6) // two columns, six pixels: three words
			for (int x = 0; x < renderer::width; x += 2, w += 3) {
				const uint32_t c0 = rgb2[in[x] & 0xFF], c1 = rgb2[in[x + 1] & 0xFF];
				w[0] = c0;
				w[1] = two(c0 & 0xFFFF, c1 & 0xFFFF);
				w[2] = c1;
			}
		else if (v.xscale2 == 3) // four columns, six pixels: each pair of columns as 2 and 1, as the rows are
			for (int x = 0; x < renderer::width; x += 4, w += 3) {
				const uint32_t c0 = rgb2[in[x] & 0xFF] & 0xFFFF, c1 = rgb2[in[x + 1] & 0xFF] & 0xFFFF;
				const uint32_t c2 = rgb2[in[x + 2] & 0xFF] & 0xFFFF, c3 = rgb2[in[x + 3] & 0xFF] & 0xFFFF;
				w[0] = two(c0, c0);
				w[1] = two(c1, c2);
				w[2] = two(c2, c3);
			}
		else
			for (int x = 0; x < renderer::width; x++)
				w[x] = rgb2[in[x] & 0xFF];
	}
}

} // namespace

uint32_t actions_of(const keys & k) {
	using namespace platform;
	uint32_t a = 0;
	// The arrows: forward and back, or with SHIFT held, looking up and down. Unlike the GBA,
	// which has fewer keys, turning still works while looking.
	if (k.up)
		a |= k.shift ? act_look_up : act_forward;
	if (k.down)
		a |= k.shift ? act_look_down : act_back;
	if (k.left)
		a |= act_turn_left;
	if (k.right)
		a |= act_turn_right;
	if (k.four)
		a |= act_strafe_left;
	if (k.six)
		a |= act_strafe_right;
	if (k.eight)
		a |= act_rise;
	if (k.two)
		a |= act_sink;
	if (k.alpha)
		a |= act_walk;
	if (k.five)
		a |= act_attack;
	if (k.f5)
		a |= act_view_0;
	if (k.f1)
		a |= act_view_0 << 1;
	if (k.f2)
		a |= act_view_0 << 2;
	if (k.f3)
		a |= act_view_0 << 3;
	if (k.f4)
		a |= act_fly;
	if (k.f6)
		a |= act_clock;
	if (k.optn)
		a |= act_light;
	if (k.exe)
		a |= act_next_camera;
	if (k.exit)
		a |= act_quit;
	return a;
}

} // namespace cg50

namespace platform {

renderer::pixel * frame() { return cg50::fb; }

void set_palette(const uint16_t * colours) {
	for (int i = 0; i < 256; i++)
		cg50::rgb2[i] = cg50::to_rgb565(colours[i]) * 0x10001u;
}

int num_views() { return cg50::num_views; }
const view & view_of(int v) { return cg50::views[v].v; }
void show_view(int v) { cg50::view_now = v; }

// The sprites are drawn over the frame at the screen's resolution, in present(), behind the HUD's
// text by the depth buffer.
namespace {
const sprites::item * items;
int num_items;
} // namespace

void sprites_ahead(const sprites::item * list, int n) {
	items = list;
	num_items = n;
}

void frame_drawn() {}

void present() {
	uint16_t * const screen = cg50::vram();
	cg50::blit(screen);
	// The sprites at the screen's own resolution, over the frame where blit() put it.
	const cg50::screen_view & v = cg50::views[cg50::view_now];
	const cg50::placement p = cg50::place(v);
	const sprites::screen to { screen, cg50::screen_w, p.x0, p.y0, v.xscale2, v.yscale2 };
	for (int i = 0; i < num_items; i++) {
		const sprites::item & it = items[i];
		if (it.sheet == sprites::spot_sheet)
			sprites::spot(to, it.feet, it.radius, it.colour, it.glow, it.level);
		else
			sprites::draw(to, it.sheet, it.column, it.dir, it.feet);
	}
	cg50::update();
}

// The calculator has no sound: the captions say the lines.
void play_music(const char *) {}
void play_voice(const char *) {}

void show_picture(const resources::image * im, int level) {
	using cg50::screen_h;
	using cg50::screen_w;
	uint16_t * const vram = cg50::vram();
	memset(vram, 0, screen_w * screen_h * sizeof(uint16_t));
	if (im && im->w <= screen_w && im->h <= screen_h) {
		uint16_t colours[16];
		for (int i = 0; i < 16; i++) {
			const uint16_t c = im->colours[i];
			colours[i] = static_cast<uint16_t>((((c >> 11) * level) >> 8) << 11 | ((((c >> 5) & 63) * level) >> 8) << 5 |
			                                   (((c & 31) * level) >> 8));
		}
		const int x0 = (screen_w - im->w) / 2, y0 = (screen_h - im->h) / 2;
		const uint8_t * px = im->pixels();
		for (int y = 0; y < im->h; y++) {
			uint16_t * row = vram + (y0 + y) * screen_w + x0;
			for (int x = 0; x < im->w; x += 2, px++) {
				row[x] = colours[*px >> 4];
				row[x + 1] = colours[*px & 15];
			}
		}
	}
	cg50::update();
}

const char * help(int line, bool flying) {
	static const char * const walking[] = { "ARROWS MOVE  SHIFT LOOK", "4 6 STRAFE 8 JUMP ALPHA WALK",
		                                    "5 SWING  F4 FLY  EXE NEXT", "F1-3 F5 VIEW F6 MHZ OPTN LIT" };
	static const char * const flight[] = { "ARROWS MOVE  SHIFT LOOK", "4 6 STRAFE  8 2 UP DOWN",
		                                   "F4 WALK  EXE NEXT CAMERA", "F1-3 F5 VIEW F6 MHZ OPTN LIT" };
	return line >= 0 && line < 4 ? (flying ? flight : walking)[line] : nullptr;
}

// The SH4's caches serve the textures where they are, in the add-in.
uint8_t * texture_ram(uint32_t & size) {
	size = 0;
	return nullptr;
}

} // namespace platform
