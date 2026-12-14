// The GBA side of showing frames, shared by the ROMs that render: keys, mode 4's two pages,
// the three views and the fps text.
#pragma once
#include <stdint.h>

#include "gba.h"
#include "hud.h"
#include "render.h"

namespace screen {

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

inline uint16_t keys() { return static_cast<uint16_t>(~REG_KEYINPUT & 0x3FF); }

// Mode 4, page-flipped: draw into back(), then flip() shows it at the next vertical blank.
inline int & shown() {
	static int page = 0;
	return page;
}
inline uint16_t * back() { return reinterpret_cast<uint16_t *>(0x06000000 + (shown() ^ 1) * 0xA000); }
inline void flip() {
	while (REG_VCOUNT >= 160) {
	}
	while (REG_VCOUNT < 160) {
	}
	shown() ^= 1;
	REG_DISPCNT = 4 | 0x400 | (shown() ? 0x10 : 0);
}

// "12.3" from cycles per frame.
inline char * fps_text(uint32_t cyc, char * out) {
	uint32_t tenths = cyc ? (gba::cpu_hz * 10u + cyc / 2) / cyc : 0;
	char * p = out;
	hud::utoa(tenths / 10, p);
	while (*p)
		p++;
	*p++ = '.';
	*p++ = static_cast<char>('0' + tenths % 10);
	*p = 0;
	return out;
}

struct view_config {
	int rows, focal;
	const char * name;
	const char * label;
};
inline constexpr view_config views[] = {
	{ 160, 120, "full_120x160", "FULL" },
	{ 128, 120, "bar_120x128", "BAR" },
	{ 80, 60, "half_120x80", "HALF" },
};
inline constexpr int num_views = sizeof views / sizeof views[0];

// Switches the renderer and the display to view v.
inline void set_view(int v) {
	renderer::set_view(views[v].rows, views[v].focal);
	REG_BG2PA = 0x100;
	REG_BG2PD = views[v].rows == 80 ? 0x80 : 0x100; // show each row twice
	// Whatever the view leaves below it is the status bar: black on both pages.
	for (int page = 0; page < 2; page++) {
		uint16_t * fb = reinterpret_cast<uint16_t *>(0x06000000 + page * 0xA000);
		int from = views[v].rows == 80 ? renderer::max_rows : views[v].rows;
		for (int i = from * renderer::width; i < renderer::max_rows * renderer::width; i++)
			fb[i] = 0;
	}
}

} // namespace screen
