// Sprites drawn over the renderer's frame: the soldiers, prerendered from the game's own model
// (native/tools/render_soldiers.gd) and put in a map's palette (native/tools/sprites.py), which
// describes the data. A sprite stands on a point, seen from one of eight directions, scaled with
// distance and shaded through the map's fog. With RENDER_DEPTH (the fx-CG50's build) each pixel
// is tested against the frame's depth, so walls and hills hide it; without, it is drawn over all.
#pragma once
#include <stdint.h>

namespace sprites {

constexpr int dirs = 8;
enum anim : uint8_t { idle, run, talk, anims };

// blob: sprites.py's output, read in place. False if it isn't one.
bool init(const uint8_t * blob);
bool ready();
// The sheet named name ("Bob"), or -1.
int sheet_of(const char * name);
// The column of anim a that shows ms into it (looping).
int column_of(anim a, uint32_t ms);
// Which direction a sprite facing yaw is seen from, by a camera at eye (both 1024 to a turn).
int dir_of(int yaw, const int32_t pos[3], const int32_t eye[3]);
// Draws column c of sheet s, seen from direction d, its feet at feet (Q16 map units), over the
// renderer's last frame in fb. Draw the farthest first.
void draw(uint16_t * fb, int s, int c, int d, const int32_t feet[3]);

} // namespace sprites
