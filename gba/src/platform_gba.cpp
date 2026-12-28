// The GBA's side of platform.h, and main(). The renderer draws straight into mode 4's hidden page
// (each of its cells is two mode-4 pixels), which present() shows at the next vertical blank. The
// sprites are drawn into it too, before the HUD (sprites_gba.h). The music and the soldiers' lines
// play from the cartridge (sound_gba.h). The maps, their hulls and the
// resource pack with the sprites are in the cartridge (gamedata.S), read in place.
//
// Keys:
//   D-pad up/down     forward / back          L / R          strafe
//   D-pad left/right  turn                    A              jump (flying: up)
//   Select + up/down  look up / down          B              swing or fire what is held (flying: down)
//   Select + L / R    change the view         Start          fly from here / walk from here
//   Select + A        the map's next camera
//   In the credits, A or B goes on; on the black after them, any button starts the game again.
#include <stdint.h>

#include "game.h"
#include "gba.h"
#include "platform.h"
#include "render.h"
#include "resources.h"
#include "sound_gba.h"
#include "sprites_gba.h"
#include "walk.h"

// gamedata.S: the island (its ground with the margin of sea the ARM ground loop needs) and the
// cathedral, their hulls, and the resource pack, little-endian.
extern "C" const uint8_t island_blob[], island_hulls[], cathedral_blob[], cathedral_hulls[], resource_pack[];
extern "C" char __ewram_bss_end[];

namespace {

enum key_bits {
	key_a = 1,
	key_b = 2,
	key_select = 4,
	key_start = 8,
	key_right = 16,
	key_left = 32,
	key_up = 64,
	key_down = 128,
	key_r = 256,
	key_l = 512
};

[[maybe_unused]] uint16_t keys() { return static_cast<uint16_t>(~REG_KEYINPUT & 0x3FF); }

// Mode 4. The renderer draws into a buffer not on the screen; queue() has the vertical blank's
// interrupt show it (gba::screens) and goes on to the next at once, with no wait for the blank,
// where there is a buffer free. In the half-rows view there are four: each page's top and bottom
// 80 rows, the bottom shown by BG2's reference row. The other views, and the pictures, fill a page,
// so there are two, and queue() waits for the one it queued to be shown before drawing over the
// other.
int buffers = 2; // 2 or 4
int drawing = 1; // the buffer drawn into
uint16_t * page(int p) { return reinterpret_cast<uint16_t *>(0x06000000 + p * 0xA000); }
uint16_t * buffer(int b) { return buffers == 4 ? page(b >> 1) + (b & 1) * 80 * renderer::width : page(b); }
uint16_t * hidden() { return buffer(drawing); }
uint16_t dispcnt_of(int b) { return static_cast<uint16_t>(4 | 0x400 | ((buffers == 4 ? b >> 1 : b) ? 0x10 : 0)); } // mode 4, BG2
int32_t bg2y_of(int b) { return buffers == 4 && (b & 1) ? 80 << 8 : 0; }
uint16_t display() { return dispcnt_of(gba::screens.shown); }
void wait_vblank() {
	while (REG_VCOUNT >= 160) {
	}
	while (REG_VCOUNT < 160) {
	}
}
// The buffer drawn shown at the next vertical blank (in place of one queued and not yet shown), and
// the next to draw: one neither on the screen nor queued.
void queue() {
	REG_IME = 0;
	gba::screens.dispcnt = dispcnt_of(drawing);
	gba::screens.bg2y = bg2y_of(drawing);
	gba::screens.queued = static_cast<int8_t>(drawing);
	REG_IME = 1;
	for (;;) {
		REG_IME = 0;
		const int shown = gba::screens.shown, queued = gba::screens.queued;
		REG_IME = 1;
		for (int b = 0; b < buffers; b++)
			if (b != shown && b != queued) {
				drawing = b;
				return;
			}
	}
}
// The buffer drawn, on the screen when this returns.
[[maybe_unused]] void flip() {
	const int drawn = drawing;
	queue();
	while (gba::screens.shown != drawn) {
	}
}
// n buffers, the first on the screen now (the interrupt's queue emptied), the second to draw.
void use_buffers(int n) {
	while (gba::screens.queued >= 0) {
	}
	wait_vblank(); // the switch below between frames
	buffers = n;
	REG_IME = 0;
	gba::screens.shown = 0;
	REG_DISPCNT = dispcnt_of(0);
	REG_BG2Y = bg2y_of(0);
	REG_IME = 1;
	drawing = 1;
}

// The views, the default first: half the rows, shown twice each, is the one that keeps the island
// at 15 fps or more almost everywhere (ISLAND.md).
constexpr platform::view views[] = {
	{ 80, 60, 120, "HALF" }, // 120 x 80, each row shown twice
	{ 128, 120, 120, "BAR" }, // 120 x 128, a 32-row bar below
	{ 160, 120, 120, "FULL" }, // the whole screen
};
constexpr int num_views = sizeof views / sizeof views[0];

// Textures copied out of the cartridge, if they fit (the cathedral's take 72 KB): EWRAM's 16-bit
// bus with no wait states, against the cartridge's waits.
uint8_t tex_ram[80 * 1024] EWRAM_BSS;

} // namespace

#ifdef GBA_CHECK
#include "check_gba.h"
#endif
#ifdef GBA_DEMO
#include "demo_gba.h"
#endif

namespace platform {

uint16_t * frame() { return hidden(); }

void set_palette(const uint16_t * colours) {
	for (int i = 0; i < 256; i++)
		PALETTE[i] = colours[i];
	gba_sprites::set_palette(colours);
	REG_DISPCNT = display();
}

int num_views() { return ::num_views; }
const view & view_of(int v) { return views[v]; }

void show_view(int v) {
	use_buffers(views[v].rows == 80 ? 4 : 2);
	REG_BG2PA = 0x100;
	REG_BG2PD = views[v].rows == 80 ? 0x80 : 0x100; // show each row twice
	gba_sprites::set_row_px(views[v].rows == 80 ? 2 : 1);
	// Whatever the view leaves below it is the status bar: black on both pages.
	const int from = views[v].rows == 80 ? renderer::max_rows : views[v].rows;
	for (int p = 0; p < 2; p++) {
		uint16_t * fb = page(p);
		for (int i = from * renderer::width; i < renderer::max_rows * renderer::width; i++)
			fb[i] = 0;
	}
}

void sprites_ahead(const sprites::item * items, int n) { gba_sprites::ahead(items, n); }
void frame_drawn() { gba_sprites::draw(hidden()); }
#if !defined(GBA_CHECK) && !defined(GBA_DEMO)
void present() { queue(); }
#endif

uint32_t actions() {
#ifdef GBA_DEMO
	return demo::actions();
#endif
	const uint16_t k = keys();
	uint32_t a = 0;
#ifdef GBA_CHECK
	if (k & check::quit)
		return act_quit;
#endif
	if (k & key_select) { // Select chords: looking, the views, the next camera
		if (k & key_up)
			a |= act_look_up;
		if (k & key_down)
			a |= act_look_down;
		if (k & key_l)
			a |= act_view_prev;
		if (k & key_r)
			a |= act_view_next;
		if (k & key_a)
			a |= act_next_camera;
		return a;
	}
	if (k & key_up)
		a |= act_forward;
	if (k & key_down)
		a |= act_back;
	if (k & key_left)
		a |= act_turn_left;
	if (k & key_right)
		a |= act_turn_right;
	if (k & key_l)
		a |= act_strafe_left;
	if (k & key_r)
		a |= act_strafe_right;
	if (k & key_a)
		a |= act_rise;
	if (k & key_b)
		a |= act_attack | act_sink; // walking, the one; flying, the other
	if (k & key_start)
		a |= act_fly;
	return a;
}

const char * help(int line, bool flying) {
	static const char * const walking[] = { "PAD MOVE  SELECT UP DOWN LOOK", "L R STRAFE  A JUMP  B SWING",
		                                    "START FLY  SELECT L R VIEW", nullptr };
	static const char * const flight[] = { "PAD MOVE  SELECT UP DOWN LOOK", "L R STRAFE  A UP  B DOWN",
		                                   "START WALK  SELECT L R VIEW", nullptr };
	return line >= 0 && line < 4 ? (flying ? flight : walking)[line] : nullptr;
}

#ifndef GBA_CHECK
// Timers 2 and 3 count CPU cycles, 2^24 a second.
uint32_t ticks() { return gba::cycles(); }
#endif
uint32_t ticks_to_us(uint32_t t) { return static_cast<uint32_t>((static_cast<uint64_t>(t) * 15625) >> 18); }

uint8_t * texture_ram(uint32_t & size) {
	size = sizeof tex_ram;
	return tex_ram;
}

// The pack is in the cartridge, its entries read where they are: nothing to free.
const uint8_t * resource_index() { return resource_pack; }
const uint8_t * load_resource(const resources::entry & e) { return resource_pack + e.offset; }
void free_resource(const uint8_t *) {}

void play_music(const char * name) { gba_sound::play_music(name); }
void play_voice(const char * name) { gba_sound::play_voice(name); }

// One clock, 16.78 MHz.
void fast_clock(bool) {}
int clock_mhz() { return 0; }

// The picture (packed to fit 240 x 160) on the whole screen at full rows, its 16 colours the
// palette's first, black (17th) around it. With no picture the page is colour 0, black in the maps'
// palettes too, so that it stays black while a map loads after it.
void show_picture(const resources::image * im, int level) {
	const uint8_t black = im ? 16 : 0;
	if (buffers != 2)
		use_buffers(2); // a whole page
	PALETTE[black] = 0;
	uint16_t * const fb = hidden();
	for (int i = 0; i < 240 * 160 / 2; i++)
		fb[i] = black * 0x101;
	if (im && im->w <= 240 && im->h <= 160) {
		for (int i = 0; i < 16; i++) { // RGB565 to BGR555, times level
			const uint16_t c = im->colours[i];
			const int r = ((c >> 11) * level) >> 8, g = (((c >> 6) & 31) * level) >> 8, b = ((c & 31) * level) >> 8;
			PALETTE[i] = static_cast<uint16_t>(r | g << 5 | b << 10);
		}
		const int x0 = (240 - im->w) / 4 * 2, y0 = (160 - im->h) / 2; // even: two pixels a cell
		const uint8_t * px = im->pixels();
		for (int y = 0; y < im->h; y++) {
			uint16_t * row = fb + ((y0 + y) * 240 + x0) / 2;
			for (int x = 0; x < im->w; x += 2, px++)
				row[x / 2] = static_cast<uint16_t>((*px >> 4) | (*px & 15) << 8);
		}
	}
	REG_BG2PD = 0x100;
	present();
}

uint32_t free_ram() { return 0x02040000u - reinterpret_cast<uint32_t>(__ewram_bss_end); }

} // namespace platform

extern "C" int main();

int main() {
	gba::set_cart_timing();
	gba::start_log();
	gba::start_cycle_counter();
	gba_sound::init();
	renderer::clock = [] { return gba::cycles(); };
#ifdef GBA_CHECK
	check::walk_hashes();
#endif
	if (!game::init({ island_blob, island_hulls }, { cathedral_blob, cathedral_hulls })) {
		gba::log("a map or hull blob was rejected");
		for (;;) {
		}
	}
	while (game::frame()) {
	}
#ifdef GBA_CHECK
	check::log_sprite_time();
#endif
#ifdef GBA_DEMO
	demo::log_end();
#endif
	gba::log("CHECK DONE"); // the check's script quits; the game itself never does
	for (;;) {
	}
}
