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
// open: the BSP left pixels undrawn; if not, there is only what it drew to hide, and draw stops
// past the farthest of that (renderer::far_w).
int draw(renderer::pixel * fb, const int32_t cam[3], int yaw, int cy, bool open);
#ifndef RENDER_DEPTH
// Before the BSP: how high the ground can reach, by the highest of it in each stretch of the view
// from cam, the horizon at row cy. Then reach(z) is a row that no ground nearer than z (Q16) is
// above.
void look(const int32_t cam[3], int yaw, int cy);
int reach(int32_t z);
#endif
// The sky's colour, a palette index.
uint8_t sky_index();

// For a platform that hides sprites without a depth buffer (the GBA's, gba/src/sprites_gba.h).
// During the BSP walk, watch(z, out, x0, x1) asks draw to keep, in out[0, x1 - x0), columns
// [x0, x1)'s top row of the ground nearer than z (Q16 view z, as sprites::placed's) less a
// cell: below it the ground hides a thing at z. Until draw keeps them, and if it doesn't run,
// out holds max_rows: nothing hides. False when the list is full, and then out stays so.
// render() empties the list each frame (unwatch).
constexpr int max_watched = 24;
bool watch(int32_t z, uint8_t * out, int x0, int x1);
void unwatch();

struct draw_stats {
	uint32_t steps, samples, pixels;
};
extern draw_stats stats;

} // namespace renderer::ground
