// The demo on a PC: platform.h with a 396 x 224 VRAM in memory, a scripted flight for the keys and
// a clock that moves 1/30 s a frame. It writes the frames the script marks as PPM files, so the
// calculator's screen can be checked without the calculator. Built big-endian too (Makefile's
// `sim-be`, under qemu), to check the --big-endian blob draws the same pixels.
//
//   cg50_sim MAP.bin OUTDIR
#include <stdio.h>
#include <stdlib.h>
#include <vector>

#include "demo.h"
#include "platform.h"

namespace {

uint16_t screen[platform::screen_w * platform::screen_h];
uint32_t clock_us = 0, held = 0;
int frame_no = 0;
const char * out_dir;

void write_ppm(const char * path) {
	FILE * f = fopen(path, "wb");
	if (!f) {
		perror(path);
		exit(1);
	}
	fprintf(f, "P6\n%d %d\n255\n", platform::screen_w, platform::screen_h);
	for (uint16_t c : screen) {
		unsigned char px[3] = { static_cast<unsigned char>((c >> 11) << 3),
		                        static_cast<unsigned char>(((c >> 5) & 63) << 2),
		                        static_cast<unsigned char>((c & 31) << 3) };
		fwrite(px, 3, 1, f);
	}
	fclose(f);
}

// The flight: which keys are held over which frames, and which frames to save.
struct step {
	int from, to;
	uint32_t keys;
};
using namespace platform;
const step script[] = {
	{ 0, 20, 0 }, // the start, in the nave, with the key help
	{ 20, 40, key_left },
	{ 40, 55, key_up },
	{ 55, 65, key_shift | key_up }, // look up
	{ 65, 66, key_view3 },
	{ 66, 80, key_right | key_strafe_l },
	{ 80, 81, key_view2 },
	{ 81, 95, key_shift | key_down },
	{ 95, 96, key_view1 },
	{ 96, 97, key_next },
	{ 97, 125, key_left },
	{ 125, 126, key_next },
	{ 126, 145, key_up | key_rise },
	{ 145, 146, key_exit },
};
const int saves[] = { 19, 39, 54, 64, 79, 94, 124, 144 };

} // namespace

namespace platform {
uint16_t * vram() { return screen; }
void present() {
	for (int s : saves)
		if (s == frame_no) {
			char path[512];
			snprintf(path, sizeof path, "%s/frame%03d.ppm", out_dir, frame_no);
			write_ppm(path);
		}
	frame_no++;
	clock_us += 33333;
}
uint32_t keys() {
	held = 0;
	for (const step & s : script)
		if (frame_no >= s.from && frame_no < s.to)
			held |= s.keys;
	return held;
}
uint32_t ticks() { return clock_us; }
uint32_t ticks_to_us(uint32_t t) { return t; }
} // namespace platform

int main(int argc, char ** argv) {
	if (argc < 3) {
		fprintf(stderr, "usage: %s MAP.bin OUTDIR\n", argv[0]);
		return 2;
	}
	out_dir = argv[2];
	FILE * f = fopen(argv[1], "rb");
	if (!f) {
		perror(argv[1]);
		return 1;
	}
	std::vector<uint8_t> blob;
	int ch;
	while ((ch = fgetc(f)) != EOF)
		blob.push_back(static_cast<uint8_t>(ch));
	fclose(f);
	if (!demo::init(blob.data())) {
		fprintf(stderr, "map blob rejected (the wrong byte order for this CPU?)\n");
		return 1;
	}
	while (demo::frame()) {
	}
	printf("%d frames\n", frame_no);
	return 0;
}
