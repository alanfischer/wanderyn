// The ground: the island's heightfield, drawn by columns after the BSP, into the pixels the BSP
// left undrawn (palette index 0), then the sky above it. Part of the renderer (render.cpp calls
// it); see ground.cpp.
#pragma once
#include <stdint.h>

#include "map.h"
#include "render.h"

namespace renderer::ground {

// From the blob's ground, fog and colormap sections; false (and no ground) if it has none.
bool init(const map::header * hdr, const uint8_t * blob);
bool present();
// The view, as renderer::set_view has it.
void set_view(int rows, int focal);
// cam: Q16 map units. cy: the row the horizon is on. fb as renderer::render's. Returns the
// first row any ground reached: what is undrawn above it is sky, for the caller to fill (it knows
// the undrawn runs); the sky from there down, this has filled.
int draw(renderer::pixel * fb, const int32_t cam[3], int yaw, int cy);
// The sky's colour, a palette index.
uint8_t sky_index();

struct draw_stats {
	uint32_t steps, samples, pixels;
};
extern draw_stats stats;

} // namespace renderer::ground
