// The GBA's side of platform.h, and main(). The renderer draws straight into mode 4's hidden page
// (each of its cells is two mode-4 pixels), which present() shows at the next vertical blank. The
// maps and their hulls are in the cartridge (gamedata.S), read in place.
//
// Sprites: not drawn yet, so the ROM has no resource pack, and the soldiers play their part
// unseen, their lines as captions. The game hands the sprites over each frame as on the
// calculator, but mode 4's pixels are indices into the map's palette, which the map uses all of,
// so the calculator's RGB565 sprites can't go over the frame as they are: they need the map's
// palette, or the GBA's own sprite hardware (OBJ), with its own palettes. When they can be drawn,
// the pack goes into the cartridge beside the maps (native/maps.mk's SHEETS, little-endian), read
// in place: resource_index() and load_resource() then point into it.
//
// Keys:
//   D-pad up/down     forward / back          L / R          strafe
//   D-pad left/right  turn                    A              jump (flying: up)
//   Select + up/down  look up / down          B (held)       walk, not run (flying: down)
//   Select + L / R    change the view         Start          fly from here / walk from here
//   Select + A        the map's next camera
#include <stdint.h>

#include "game.h"
#include "gba.h"
#include "platform.h"
#include "render.h"
#include "walk.h"

// gamedata.S: the island (its ground with the margin of sea the ARM ground loop needs) and the
// cathedral, and their hulls, little-endian.
extern "C" const uint8_t island_blob[], island_hulls[], cathedral_blob[], cathedral_hulls[];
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

// Mode 4, page-flipped: the renderer draws into the hidden page, and present() shows it at the next
// vertical blank.
int page_shown = 0;
uint16_t * page(int p) { return reinterpret_cast<uint16_t *>(0x06000000 + p * 0xA000); }
uint16_t * hidden() { return page(page_shown ^ 1); }
void flip() {
	while (REG_VCOUNT >= 160) {
	}
	while (REG_VCOUNT < 160) {
	}
	page_shown ^= 1;
	REG_DISPCNT = 4 | 0x400 | (page_shown ? 0x10 : 0);
}

// The views, the default first: half the rows, shown twice each, is the one that keeps the island
// at 15 fps or more almost everywhere (ISLAND.md).
constexpr platform::view views[] = {
	{ 80, 60, "HALF" }, // 120 x 80, each row shown twice
	{ 128, 120, "BAR" }, // 120 x 128, a 32-row bar below
	{ 160, 120, "FULL" }, // the whole screen
};
constexpr int num_views = sizeof views / sizeof views[0];

// Textures copied out of the cartridge, if they fit (the cathedral's take 72 KB): EWRAM's 16-bit
// bus with no wait states, against the cartridge's waits.
uint8_t tex_ram[80 * 1024] EWRAM_BSS;

} // namespace

#ifdef GBA_CHECK
#include "check_gba.h"
#endif

namespace platform {

uint16_t * frame() { return hidden(); }

void set_palette(const uint16_t * colours) {
	for (int i = 0; i < 256; i++)
		PALETTE[i] = colours[i];
	REG_DISPCNT = 4 | 0x400 | (page_shown ? 0x10 : 0);
}

int num_views() { return ::num_views; }
const view & view_of(int v) { return views[v]; }

void show_view(int v) {
	REG_BG2PA = 0x100;
	REG_BG2PD = views[v].rows == 80 ? 0x80 : 0x100; // show each row twice
	// Whatever the view leaves below it is the status bar: black on both pages.
	const int from = views[v].rows == 80 ? renderer::max_rows : views[v].rows;
	for (int p = 0; p < 2; p++) {
		uint16_t * fb = page(p);
		for (int i = from * renderer::width; i < renderer::max_rows * renderer::width; i++)
			fb[i] = 0;
	}
}

#ifndef GBA_CHECK
void present(const sprites::item *, int) { flip(); }
#endif

uint32_t actions() {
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
		a |= act_walk | act_sink;
	if (k & key_start)
		a |= act_fly;
	return a;
}

const char * help(int line, bool flying) {
	static const char * const walking[] = { "PAD MOVE  SELECT UP DOWN LOOK", "L R STRAFE  A JUMP  B WALK",
		                                    "START FLY  SELECT L R VIEW" };
	static const char * const flight[] = { "PAD MOVE  SELECT UP DOWN LOOK", "L R STRAFE  A UP  B DOWN",
		                                   "START WALK  SELECT L R VIEW" };
	return line >= 0 && line < 3 ? (flying ? flight : walking)[line] : nullptr;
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

// No pack until the sprites can be drawn (above).
const uint8_t * resource_index() { return nullptr; }
const uint8_t * load_resource(const resources::entry &) { return nullptr; }

uint32_t free_ram() { return 0x02040000u - reinterpret_cast<uint32_t>(__ewram_bss_end); }

} // namespace platform

extern "C" int main();

int main() {
	gba::set_cart_timing();
	gba::start_log();
	gba::start_cycle_counter();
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
	gba::log("CHECK DONE"); // the check's script quits; the game itself never does
	for (;;) {
	}
}
