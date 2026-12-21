// What the demo needs of a platform: a 16-bit RGB565 screen, the keys, a clock, and the resource
// pack beside it. The calculator's is platform_gint.cpp (gint, from the fxSDK); the PC's is
// sim/main.cpp.
#pragma once
#include <stdint.h>

#include "resources.h"

namespace platform {

constexpr int screen_w = 396, screen_h = 224; // the fx-CG50's display, as gint drives it

enum key_bits : uint32_t {
	key_up = 1u << 0,
	key_down = 1u << 1,
	key_left = 1u << 2,
	key_right = 1u << 3,
	key_shift = 1u << 4, // held: the arrows look up and down
	key_strafe_l = 1u << 5, // 4
	key_strafe_r = 1u << 6, // 6
	key_rise = 1u << 7, // 8: jump, walking; up, flying
	key_sink = 1u << 8, // 2: down, flying
	key_view1 = 1u << 9, // F1: big
	key_view2 = 1u << 10, // F2: the GBA's frame, 1:1
	key_view3 = 1u << 11, // F3: chunky and fast
	key_next = 1u << 12, // EXE: jump to the next benchmark camera
	key_exit = 1u << 13, // EXIT: leave the add-in
	key_mode = 1u << 14, // F4: walk or fly
	key_walk = 1u << 15, // ALPHA, held: walk, not run
	key_attack = 1u << 16, // 5: swing what the player holds
	key_view4 = 1u << 17, // F5: sharp, 240 columns
	key_clock = 1u << 18, // F6: the CPU's clock, fast or as the calculator sets it
	key_light = 1u << 19, // OPTN: the maps' lightmaps on or off
};

uint16_t * vram(); // screen_w x screen_h RGB565 cells, row after row: the frame present() shows next
void present();
uint32_t keys(); // key_bits held now
uint32_t ticks(); // a free-running counter that counts up, wrapping
uint32_t ticks_to_us(uint32_t ticks); // a difference of ticks() in microseconds

// The resource pack (native/src/resources.h; on the calculator, Wanderyn.res beside the add-in):
// its header and entries, in RAM, or null if there is none. And an entry's data, read into RAM,
// where it stays till it is freed; null if it can't be.
const uint8_t * resource_index();
const uint8_t * load_resource(const resources::entry & e);
void free_resource(const uint8_t * data);
// Bytes of RAM still free for more (UINT32_MAX where it isn't counted, as on the PC).
uint32_t free_ram();

// The CPU's clock: fast (the fx-CG50's 232 MHz, gint's and Ptune's F4) or as it was when the
// add-in started, which it is again on leaving. And the clock now, MHz (0 where it isn't known).
void fast_clock(bool on);
int clock_mhz();

} // namespace platform
