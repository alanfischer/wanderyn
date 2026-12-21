// The sprites on the GBA, drawn in software into mode 4's frame, at the renderer's resolution, under
// the HUD's text. The GBA has no depth buffer (the renderer's loops that would write one are ARM in
// IWRAM, which is full), so walls hide a sprite another way: the renderer walks the map front to
// back, and when it reaches the leaf a sprite stands in (render.h's watch_leaf and leaf_reached),
// what nothing nearer has drawn yet, its undrawn runs, is where the sprite can show. That is kept
// as a mask over the sprite's cell, and once the frame is drawn the sprite goes where the mask is
// open. A sprite whose leaf the walk never reaches (another room, or hidden whole) isn't drawn.
//
// A held weapon (a sheet with flag_screen) isn't in the map: it is drawn last, with no mask, in
// the square at the view's right end, as tall as the view, as the calculator draws it.
//
// Colours: mode 4's pixels are indices into the map's 256 colours, so each of a sheet's 15
// colours is matched to the nearest of them, after fading it into the fog (in 1/8 steps, cached
// for each sheet and step). A fire's light is added to the colour under it, and the sum matched
// (through a 16 x 16 x 16 table, filled as colours come up).
//
// The island's ground is drawn after the walk, front to back in lines of equal depth, into what the
// walk left undrawn. It keeps, for each sprite's depth, each column's top row of the ground nearer
// than the sprite (ground.h's watch), and below that row the sprite doesn't show: hills
// hide what is behind them.
#pragma once
#include "sprites.h"

namespace gba_sprites {

// The frame's sprites (platform::sprites_ahead), before the renderer draws it: marks their leaves.
void ahead(const sprites::item * items, int n);
// Once the renderer has drawn the frame into fb, before the HUD: draws them into it.
void draw(uint16_t * fb);
// The screen's pixels down a row of the view (2: each row shown twice): a held weapon's square is
// square on the screen.
void set_row_px(int px);
// A new map's palette (BGR555): the colours matched to the old one are forgotten.
void set_palette(const uint16_t * colours);

// For the check: CPU cycles spent, this frame, keeping masks (during the render) and drawing.
extern uint32_t mask_cycles, draw_cycles;

} // namespace gba_sprites
