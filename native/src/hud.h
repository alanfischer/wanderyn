// Text on the 120 x 160 double-wide framebuffer: a 3x5 font drawn 2 rows tall.
#pragma once
#include <stdint.h>

namespace hud {
constexpr uint8_t white = 255, black = 0;
// Draws upper-case text, digits and . , ' ! ? : % / - = ; returns the x after the last glyph. over, if
// given (the renderer's zbuf), is set nearest of all where the text is: sprites drawn over the
// frame later leave it showing.
int text(uint16_t * fb, int x, int y, const char * s, uint8_t colour = white, uint16_t * over = nullptr);
// Writes v in decimal into buf (no sign), returns buf.
char * utoa(uint32_t v, char * buf);
// Writes v tenths as "12.3" into buf, returns buf.
char * tenths(uint32_t v, char * buf);
// Appends src to dst, returns the new end.
char * cat(char * dst, const char * src);
} // namespace hud
