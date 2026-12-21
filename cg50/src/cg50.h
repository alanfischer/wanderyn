// The fx-CG50's side of platform.h, shared by the add-in (platform_gint.cpp) and its PC simulator
// (sim/main.cpp): cg50.cpp scales the renderer's frame onto the 396 x 224 RGB565 screen, draws
// the sprites over it, and has the views and the key help. Each of the two gives it the screen's
// memory and shows it, and reads its own keys (platform::actions), clock and resource pack.
#pragma once
#include <stdint.h>

#include "platform.h"

namespace cg50 {

constexpr int screen_w = 396, screen_h = 224; // the fx-CG50's display, as gint drives it

uint16_t * vram(); // screen_w x screen_h RGB565 cells, row after row: the screen update() shows next
void update();

// The calculator's keys as the game's actions, from each key held. MENU, which goes to the
// calculator's own menu, is the add-in's.
struct keys {
	bool up, down, left, right, shift, four, six, eight, two, five, f1, f2, f3, f4, f5, f6, optn, exe, exit, alpha;
};
uint32_t actions_of(const keys & k);

} // namespace cg50
