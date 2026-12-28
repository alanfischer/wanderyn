// What the engine's frame loop (loop.h) needs of a game: the other side of platform.h, which is
// what it needs of a machine. Plain functions, each defined once by the game's own files; the
// engine includes nothing else of a game's but its player_config.h (walk_player.h).
#pragma once
#include <stdint.h>

#include "caption.h"
#include "sprites.h"

namespace app {

// A tick of the world (walk::tick_us), once the player has looked and moved: the game's things.
// It may load another map (loop::load, loop::begin).
void tick();
// The player pressed act_attack, walking: just before the player's look and move of that tick.
void attack();
// After each tick, a screen's too: loop::ticks_run() counts it.
void ticked();

// A screen in place of the world (credits, a title): while screen() is true the world stands still,
// screen_tick has each tick instead, with the actions pressed since the last, and screen_frame
// shows a frame (platform::show_picture), since_us after the last tick.
bool screen();
void screen_tick(uint32_t pressed);
void screen_frame(uint32_t since_us);

// The frame's sprites as seen from eye (platform.h's sprites_ahead), the farthest first, a (Q16) of
// the way from the tick before to the last; how many into n. They stay till the next call.
const sprites::item * sprites(const int32_t eye[3], int32_t a, int & n);
// What is being said, as rows of text, at most rows_max of them; how many (0: nothing).
int caption(caption::rows & out, int rows_max);

} // namespace app
