// The sprites on the GBA's own sprite hardware (OBJ). Mode 4's pixels are indices into the map's
// palette, which the map uses all of, so the sprites can't be drawn into the frame as the
// calculator draws them: each is affine OBJs instead, with their own 16-colour palette, scaled by
// the hardware. sprites.py --gba packs each frame at a few sizes (120, 64, 32, 16 and 8 pixels a
// cell, none much bigger than the cell) as 4bpp tiles, a size over 64 pixels in pieces; the size
// nearest the sprite's on the screen is drawn, the hardware scaling it the rest of the way.
//
// What the OBJs share, and what they do when it runs out (nearest first, so the far ones give way):
//   tiles     16 KB of VRAM, 512 tiles: a soldier takes 32 at 64 pixels, 100 or so at 120. A
//             frame drawn twice is copied once. When they run out, a smaller size; then the
//             sprite is left out.
//   OBJs      128, one for each piece.
//   palettes  16 of 16 colours: one for each sheet shown, with its nearest's fog, then one for
//             each sheet and fog level (1/8 steps) while they last, then the sheet's nearest fog.
//   matrices  32 scalings: after 32, the nearest scale already made.
// Fires are semi-transparent OBJs, blended so that their light adds to what is behind them.
//
// There is no depth: an OBJ goes over the whole frame. Sprites whose point is in a part of the
// map the renderer could not see (renderer::leaf_in_view) are left out, so few show through
// walls, but one behind a wall in a room the camera sees into shows through it, and the HUD's
// text is under them. An OBJ can be scaled up to twice its size at most, so a soldier nearer than
// a metre or so (more than twice its 120 pixels) shows only its middle.
#pragma once
#include "sprites.h"

namespace obj {

// Works out the OBJs of the frame the renderer just drew, from its sprites (farthest first, as
// platform::present() has them). Before the frame is shown.
void prepare(const sprites::item * items, int n);
// Hands them to the hardware: in the vertical blank the frame is first shown in.
void commit();
// The window that keeps the OBJs off the status bar, below screen_rows, and the blend for fires.
void show_view(int screen_rows);

} // namespace obj
