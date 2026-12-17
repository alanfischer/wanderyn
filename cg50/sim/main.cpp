// The demo on a PC: platform.h with a 396 x 224 VRAM in memory, a scripted walk and flight for the
// keys and a clock that moves 1/30 s a frame. It writes the frames the script marks as PPM files,
// so the calculator's screen can be checked without the calculator, and then the walk's check
// (walk::script_hash, the GBA walk's WALK_HASH). Built big-endian too (Makefile's `sim-be`, under
// qemu), to check the --big-endian blobs draw the same pixels and walk the same steps.
//
//   cg50_sim MAP.bin HULLS.bin OUTDIR
#include <stdio.h>
#include <stdlib.h>
#include <vector>

#include "demo.h"
#include "platform.h"
#include "walk.h"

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

// The walk, then the flight: which keys are held over which frames, and which frames to save.
struct step {
	int from, to;
	uint32_t keys;
};
using namespace platform;
const step script[] = {
	{ 0, 10, 0 }, // the player start, standing, with the key help
	{ 10, 23, key_left }, // face the corridor
	{ 23, 56, key_up }, // run up it, sliding along its wall
	{ 56, 60, key_up | key_rise }, // jump
	{ 60, 80, key_up },
	{ 80, 100, key_right | key_walk | key_up }, // turn and walk
	{ 100, 101, key_mode }, // fly
	{ 101, 115, key_up | key_rise },
	{ 115, 116, key_view3 },
	{ 116, 130, key_right | key_strafe_l },
	{ 130, 131, key_view2 },
	{ 131, 145, key_shift | key_down },
	{ 145, 146, key_view1 },
	{ 146, 147, key_mode }, // walk again: the camera is outside the map, so from the start
	{ 147, 161, key_left },
	{ 161, 175, key_up },
	{ 175, 176, key_exit },
};
const int saves[] = { 9, 40, 59, 79, 99, 114, 129, 144, 160, 174 };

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

std::vector<uint8_t> read_file(const char * path) {
	std::vector<uint8_t> b;
	FILE * f = fopen(path, "rb");
	if (!f) {
		perror(path);
		exit(1);
	}
	int ch;
	while ((ch = fgetc(f)) != EOF)
		b.push_back(static_cast<uint8_t>(ch));
	fclose(f);
	return b;
}

int main(int argc, char ** argv) {
	if (argc < 4) {
		fprintf(stderr, "usage: %s MAP.bin HULLS.bin OUTDIR\n", argv[0]);
		return 2;
	}
	out_dir = argv[3];
	std::vector<uint8_t> blob = read_file(argv[1]), hulls = read_file(argv[2]);
	if (!demo::init(blob.data(), hulls.data())) {
		fprintf(stderr, "map or hull blob rejected (the wrong byte order for this CPU?)\n");
		return 1;
	}
	while (demo::frame()) {
	}
	printf("%d frames\n", frame_no);
	// The GBA walk's check: its scripted player, 1200 ticks from the start.
	const uint64_t h = walk::script_hash(1200);
	printf("WALK_HASH %016llx\n", static_cast<unsigned long long>(h));
	return 0;
}
