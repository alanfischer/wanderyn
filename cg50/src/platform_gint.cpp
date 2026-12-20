// The fx-CG50 side, on gint (the fxSDK's kernel): its VRAM and dupdate(), its keyboard, and a
// TMU through gint's profiler for the clock. Built by CMakeLists.txt, with `fxsdk build-cg`.
#include <gint/display.h>
#include <gint/gint.h>
#include <gint/keyboard.h>
#include <gint/prof.h>

#include "demo.h"
#include "platform.h"

// mapdata.S: the island and the cathedral and their hulls, --big-endian.
extern "C" const uint8_t island_blob[], island_hulls[], cathedral_blob[], cathedral_hulls[], island_sprites[];

namespace platform {

uint16_t * vram() { return gint_vram; }

void present() { dupdate(); }

uint32_t keys() {
	clearevents(); // brings keydown() up to date
	uint32_t k = 0;
	if (keydown(KEY_UP))
		k |= key_up;
	if (keydown(KEY_DOWN))
		k |= key_down;
	if (keydown(KEY_LEFT))
		k |= key_left;
	if (keydown(KEY_RIGHT))
		k |= key_right;
	if (keydown(KEY_SHIFT))
		k |= key_shift;
	if (keydown(KEY_4))
		k |= key_strafe_l;
	if (keydown(KEY_6))
		k |= key_strafe_r;
	if (keydown(KEY_8))
		k |= key_rise;
	if (keydown(KEY_2))
		k |= key_sink;
	if (keydown(KEY_F1))
		k |= key_view1;
	if (keydown(KEY_F2))
		k |= key_view2;
	if (keydown(KEY_F3))
		k |= key_view3;
	if (keydown(KEY_EXE))
		k |= key_next;
	if (keydown(KEY_EXIT))
		k |= key_exit;
	if (keydown(KEY_F4))
		k |= key_mode;
	if (keydown(KEY_ALPHA))
		k |= key_walk;
	if (keydown(KEY_MENU)) {
		gint_osmenu(); // the calculator's main menu; the demo carries on when it comes back
		clearevents();
		return 0;
	}
	return k;
}

// The profiler's TMU counts down from 0xffffffff at Pphi / 4: negated, it counts up.
uint32_t ticks() { return ~*prof_tcnt; }

uint32_t ticks_to_us(uint32_t t) {
	prof_t p = prof_make();
	p.elapsed = t;
	return prof_time(p);
}

} // namespace platform

int main() {
	prof_init();
	if (!demo::init({ island_blob, island_hulls }, { cathedral_blob, cathedral_hulls }, island_sprites)) {
		dclear(C_BLACK);
		dtext(4, 4, C_WHITE, "Wanderyn: the map blob was rejected.");
		dtext(4, 20, C_WHITE, "Was it converted with --big-endian?");
		dupdate();
		getkey();
		prof_quit();
		return 1;
	}
	while (demo::frame()) {
	}
	prof_quit();
	return 1;
}
