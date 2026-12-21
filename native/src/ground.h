// The ground: the island's heightfield, drawn by columns after the BSP, into the pixels the BSP
// left undrawn (palette index 0), then the sky above it. Part of the renderer (render.cpp calls
// it); see ground.cpp.
#pragma once
#include <stdint.h>

#include "map.h"

namespace renderer::ground {

// From the blob's ground, fog and colormap sections; false (and no ground) if it has none.
bool init(const map::header * hdr, const uint8_t * blob);
bool present();
// The view, as renderer::set_view has it.
void set_view(int rows, int focal);
// cam: Q16 map units. cy: the row the horizon is on. fb as renderer::render's. Returns the
// first row any ground reached: what is undrawn above it is sky, for the caller to fill (it knows
// the undrawn runs); the sky from there down, this has filled.
int draw(uint16_t * fb, const int32_t cam[3], int yaw, int cy);
// The sky's colour, a palette index.
uint8_t sky_index();

// For a platform that hides sprites without a depth buffer (the GBA's, gba/src/sprites_gba.h):
// the depths at which draw keeps each column's ground top so far, the top row of the ground
// nearer than that depth, less a cell. Below it in that column the ground hides a thing that far
// off. Ask
// with watch(z) (Q16 view z, as sprites::placed's) before draw, during the BSP walk: it
// returns a number for tops(), or -1 when the list is full. Once the frame is drawn, tops(k)
// has that depth's tops, a row a column, or nullptr if the frame drew no ground, so nothing
// of it hides anything. unwatch() empties the list, each frame.
constexpr int max_watched = 24;
int watch(int32_t z);
const uint8_t * tops(int k);
void unwatch();

struct draw_stats {
	uint32_t steps, samples, pixels;
};
extern draw_stats stats;

} // namespace renderer::ground
