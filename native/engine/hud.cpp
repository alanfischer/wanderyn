#include "hud.h"

#include "render.h"

namespace hud {
namespace {

// 3x5 glyphs, 15 bits, top row in the high bits, left column the high bit of each row.
uint16_t glyph(char c) {
	static const uint16_t digits[10] = {
		0x7B6F, 0x2C97, 0x73E7, 0x73CF, 0x5BC9, 0x79CF, 0x79EF, 0x7249, 0x7BEF, 0x7BCF
	};
	static const uint16_t letters[26] = { 0x2BED, 0x6BAE, 0x3923, 0x6B6E, 0x79A7, 0x79A4, 0x396B, 0x5BED, 0x7497,
	                                      0x126A, 0x5BAD, 0x4927, 0x5FED, 0x6B6D, 0x2B6A, 0x6BA4, 0x2B73, 0x6BAD,
	                                      0x388E, 0x7492, 0x5B6F, 0x5B6A, 0x5BFD, 0x5AAD, 0x5A92, 0x72A7 };
	if (c >= '0' && c <= '9')
		return digits[c - '0'];
	if (c >= 'A' && c <= 'Z')
		return letters[c - 'A'];
	if (c >= 'a' && c <= 'z')
		return letters[c - 'a'];
	switch (c) {
	case '.':
		return 0x0002;
	case ',':
		return 0x0014;
	case '\'':
		return 0x2400;
	case '!':
		return 0x2482;
	case '?':
		return 0x7282;
	case ':':
		return 0x0410;
	case '%':
		return 0x52A5;
	case '/':
		return 0x12A4;
	case '-':
		return 0x01C0;
	case '=':
		return 0x0E38;
	default:
		return 0;
	}
}

// The text grid's pixel x, y: as many columns as make one of the grid's.
void dot(renderer::pixel * fb, int x, int y, uint8_t c, uint16_t * over) {
	if (x < 0 || x >= columns || y < 0 || y + 1 >= renderer::max_rows)
		return;
	const renderer::pixel v = renderer::pixel_of(c);
#ifdef RENDER_WIDE
	const int k = renderer::width / columns;
	for (int i = y * renderer::width + x * k, e = i + k; i < e; i++) {
		fb[i] = fb[i + renderer::width] = v;
		if (over)
			over[i] = over[i + renderer::width] = 0xFFFF;
	}
#else // one column to the grid's
	fb[y * renderer::width + x] = v;
	fb[(y + 1) * renderer::width + x] = v;
	if (over)
		over[y * renderer::width + x] = over[(y + 1) * renderer::width + x] = 0xFFFF;
#endif
}

} // namespace

int text(renderer::pixel * fb, int x, int y, const char * s, uint8_t colour, uint16_t * over) {
	for (; *s; s++, x += 4) {
		uint16_t g = glyph(*s);
		for (int row = 0; row < 5; row++)
			for (int col = 0; col < 3; col++)
				if (g & (1 << (14 - row * 3 - col))) {
					dot(fb, x + col + 1, y + row * 2 + 1, black, over);
					dot(fb, x + col, y + row * 2, colour, over);
				}
	}
	return x;
}

char * utoa(uint32_t v, char * buf) {
	char tmp[12];
	int n = 0;
	do {
		tmp[n++] = static_cast<char>('0' + v % 10);
		v /= 10;
	} while (v);
	for (int i = 0; i < n; i++)
		buf[i] = tmp[n - 1 - i];
	buf[n] = 0;
	return buf;
}

char * tenths(uint32_t v, char * buf) {
	char * p = buf;
	utoa(v / 10, p);
	while (*p)
		p++;
	*p++ = '.';
	*p++ = static_cast<char>('0' + v % 10);
	*p = 0;
	return buf;
}

char * cat(char * dst, const char * src) {
	while (*src)
		*dst++ = *src++;
	*dst = 0;
	return dst;
}

} // namespace hud
