// The demo on a PC: platform.h with a 396 x 224 VRAM in memory, a scripted walk and flight for the
// keys and a clock that moves 1/30 s a frame. It writes the frames the script marks as PPM files,
// so the calculator's screen can be checked without the calculator, and then the walk's checks
// (walk::script_hash, the GBA walk's WALK_HASH) on each map. Built big-endian too (Makefile's
// `sim-be`, under qemu), to check the --big-endian blobs draw the same pixels and walk the same
// steps.
//
// The script starts on the island, walks and flies, then flies into the island's way into the
// cathedral (demo.h's exit) and walks the cathedral. With a last argument of `story`, it plays
// the soldiers' part instead: flying, it watches Bob talk and walk off, then Jeff and Fred.
//
//   cg50_sim ISLAND.bin ISLAND_HULLS.bin CATHEDRAL.bin CATHEDRAL_HULLS.bin RESOURCES.res OUTDIR [story]
#include <stdio.h>
#include <stdlib.h>
#include <iterator>
#include <string>
#include <vector>

#include "demo.h"
#include "host_file.h"
#include "platform.h"
#include "walk.h"

namespace {

alignas(4) uint16_t screen[platform::screen_w * platform::screen_h]; // word aligned, as gint's VRAM
uint32_t clock_us = 0, held = 0;
int frame_no = 0;
int entered = -1; // the frame the cathedral was entered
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
	// The island.
	{ 0, 10, 0 }, // the player start, the lifeboat, standing, with the key help and the map's name
	{ 10, 40, key_up }, // run up the shore
	{ 40, 44, key_up | key_rise }, // jump
	{ 44, 45, key_mode }, // fly
	{ 45, 75, key_up | key_rise },
	{ 75, 85, key_shift | key_down }, // look down
	{ 95, 96, key_mode }, // walk again
	// 96: placed at the island's north end, by the way into the cathedral (below), facing it
	{ 98, 125, key_up }, // to the hole and down it: the cathedral
	// The cathedral (entered at frame 142), from its start, walking: its corridor.
	{ 145, 158, key_left },
	{ 158, 191, key_up },
	{ 191, 195, key_up | key_rise },
	{ 195, 205, key_up },
	{ 205, 206, key_exit },
};
// Where the script puts the camera: frame, eye (map units), yaw.
struct put {
	int frame;
	int32_t eye[3];
	int yaw;
};
const put puts_[] = {
	{ 96, { 1000, 3260, 150 }, 768 },
};
const int saves[] = { 9, 39, 74, 94, 97, 110, 125, 141, 144, 160, 190, 204 };

// The story's script: fly (F4), then watch from where the puts put the camera.
const step story_script[] = {
	{ 0, 1, key_mode },
	{ 3600, 3601, key_exit },
};
const put story_puts[] = {
	{ 2, { 40, -2768, 60 }, 512 }, // east of Bob, facing Bob: the talk, then the run past
	{ 560, { 330, -2600, 60 }, 700 }, // by Bob's first point
	{ 1300, { -2230, -420, 60 }, 279 }, // by Jeff and Fred: they take turns
	{ 2380, { -2170, -830, 60 }, 500 }, // by their first points, near enough to send them off
};
const int story_saves[] = { 20, 300, 600, 700, 900, 1320, 1400, 1600, 1900, 2200, 2300, 2400, 2470, 2600, 3000, 3500 };
bool story_mode = false;
std::vector<uint8_t> pack; // the resource pack, read whole

} // namespace

namespace platform {
uint16_t * vram() { return screen; }
void present() {
	if (entered < 0 && demo::current_level() == demo::cathedral)
		entered = frame_no;
	for (int s : story_mode ? std::vector<int>(std::begin(story_saves), std::end(story_saves))
	                        : std::vector<int>(std::begin(saves), std::end(saves)))
		if (s == frame_no) {
			if (story_mode)
				printf("frame %d: story step %d\n", frame_no, demo::story_step());
			char path[512];
			snprintf(path, sizeof path, "%s/frame%03d.ppm", out_dir, frame_no);
			write_ppm(path);
		}
	frame_no++;
	clock_us += 33333;
}
uint32_t keys() {
	for (const put & p : story_mode ? std::vector<put>(std::begin(story_puts), std::end(story_puts))
	                                : std::vector<put>(std::begin(puts_), std::end(puts_)))
		if (p.frame == frame_no) {
			int32_t eye[3];
			for (int i = 0; i < 3; i++)
				eye[i] = p.eye[i] << 16;
			demo::place(eye, p.yaw);
		}
	held = 0;
	for (const step & s : story_mode ? std::vector<step>(std::begin(story_script), std::end(story_script))
	                                 : std::vector<step>(std::begin(script), std::end(script)))
		if (frame_no >= s.from && frame_no < s.to)
			held |= s.keys;
	return held;
}
uint32_t ticks() { return clock_us; }
uint32_t ticks_to_us(uint32_t t) { return t; }
const uint8_t * resource_index() { return pack.empty() ? nullptr : pack.data(); }
const uint8_t * load_resource(const resources::entry & e) {
	return e.offset + e.size <= pack.size() ? pack.data() + e.offset : nullptr;
}
} // namespace platform

int main(int argc, char ** argv) {
	if (argc < 7) {
		fprintf(stderr, "usage: %s ISLAND.bin ISLAND_HULLS.bin CATHEDRAL.bin CATHEDRAL_HULLS.bin RESOURCES.res OUTDIR [story]\n",
		    argv[0]);
		return 2;
	}
	out_dir = argv[6];
	story_mode = argc > 7 && std::string(argv[7]) == "story";
	std::vector<uint8_t> island = host::read_file(argv[1]), island_hulls = host::read_file(argv[2]);
	std::vector<uint8_t> cathedral = host::read_file(argv[3]), cathedral_hulls = host::read_file(argv[4]);
	pack = host::read_file(argv[5]);
	if (!demo::init({ island.data(), island_hulls.data() }, { cathedral.data(), cathedral_hulls.data() })) {
		fprintf(stderr, "a map or hull blob rejected (the wrong byte order for this CPU?)\n");
		return 1;
	}
	while (demo::frame()) {
	}
	printf("%d frames, the cathedral entered at frame %d\n", frame_no, entered);
	if (story_mode)
		return 0;
	// The GBA walk's check, on each map: its scripted player, 1200 ticks from the start.
	if (!walk::init(island.data(), island_hulls.data()))
		return 1;
	printf("WALK_HASH island %016llx\n", static_cast<unsigned long long>(walk::script_hash(1200)));
	if (!walk::init(cathedral.data(), cathedral_hulls.data()))
		return 1;
	printf("WALK_HASH cathedral %016llx\n", static_cast<unsigned long long>(walk::script_hash(1200)));
	return 0;
}
