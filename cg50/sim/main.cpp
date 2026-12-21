// The game on a PC, as the calculator runs it: platform.h through cg50.cpp, with a 396 x 224 VRAM
// in memory, a scripted walk and flight for the keys and a clock that moves 1/30 s a frame. It writes the frames the script marks as PPM files,
// so the calculator's screen can be checked without the calculator, and then the walk's checks
// (walk::script_hash, the GBA walk's WALK_HASH) on each map. Built big-endian too (Makefile's
// `sim-be`, under qemu), to check the --big-endian blobs draw the same pixels and walk the same
// steps.
//
// The script starts on the island, walks and flies, then flies into the island's way into the
// cathedral (the story's LoadLevel2) and walks the cathedral. With a last argument of `story`, it plays
// the soldiers' part instead: flying, it watches Bob talk and walk off, then Jeff and Fred. With
// `props`, it flies to look at each kind of prop on each map.
//
//   cg50_sim ISLAND.bin ISLAND_HULLS.bin CATHEDRAL.bin CATHEDRAL_HULLS.bin RESOURCES.res OUTDIR [story|props]
#include <stdio.h>
#include <stdlib.h>
#include <iterator>
#include <string>
#include <vector>

#include "cg50.h"
#include "game.h"
#include "host_file.h"
#include "platform.h"
#include "walk.h"

namespace {

alignas(4) uint16_t screen[cg50::screen_w * cg50::screen_h]; // word aligned, as gint's VRAM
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
	fprintf(f, "P6\n%d %d\n255\n", cg50::screen_w, cg50::screen_h);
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
// The calculator's keys, as the scripts hold them.
enum key_bits : uint32_t {
	key_up = 1u << 0,
	key_down = 1u << 1,
	key_left = 1u << 2,
	key_right = 1u << 3,
	key_shift = 1u << 4,
	key_strafe_l = 1u << 5, // 4
	key_strafe_r = 1u << 6, // 6
	key_rise = 1u << 7, // 8
	key_sink = 1u << 8, // 2
	key_view1 = 1u << 9, // F1
	key_view2 = 1u << 10, // F2
	key_view3 = 1u << 11, // F3
	key_next = 1u << 12, // EXE
	key_exit = 1u << 13, // EXIT
	key_mode = 1u << 14, // F4
	key_walk = 1u << 15, // ALPHA
};
uint32_t actions_of(uint32_t k) {
	cg50::keys c;
	c.up = k & key_up;
	c.down = k & key_down;
	c.left = k & key_left;
	c.right = k & key_right;
	c.shift = k & key_shift;
	c.four = k & key_strafe_l;
	c.six = k & key_strafe_r;
	c.eight = k & key_rise;
	c.two = k & key_sink;
	c.f1 = k & key_view1;
	c.f2 = k & key_view2;
	c.f3 = k & key_view3;
	c.f4 = k & key_mode;
	c.exe = k & key_next;
	c.exit = k & key_exit;
	c.alpha = k & key_walk;
	return cg50::actions_of(c);
}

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

// The props' script: for each, the map, then (flying) the camera a few metres from it.
struct look {
	int level;
	int32_t eye[3];
	int yaw;
};
const look prop_looks[] = {
	{ 0, { -2542, 272, 104 }, 512 }, // sword
	{ 0, { -2672, 402, 104 }, 768 }, // sword
	{ 0, { -2802, 272, 104 }, 0 }, // sword
	{ 0, { -2672, 142, 104 }, 256 }, // sword
	{ 0, { 882, 2208, 40 }, 512 }, // talltorch
	{ 0, { 752, 2338, 40 }, 768 }, // talltorch
	{ 0, { 622, 2208, 40 }, 0 }, // talltorch
	{ 0, { 752, 2078, 40 }, 256 }, // talltorch
	{ 0, { 868, -3424, -66 }, 512 }, // lifeboat
	{ 0, { 608, -3164, -66 }, 768 }, // lifeboat
	{ 0, { 348, -3424, -66 }, 0 }, // lifeboat
	{ 0, { 608, -3684, -66 }, 256 }, // lifeboat
	{ 0, { 642, -3264, -6 }, 512 }, // oar
	{ 0, { 512, -3134, -6 }, 768 }, // oar
	{ 0, { 382, -3264, -6 }, 0 }, // oar
	{ 0, { 512, -3394, -6 }, 256 }, // oar
	{ 0, { 18, -2800, 88 }, 512 }, // candle
	{ 0, { -112, -2670, 88 }, 768 }, // candle
	{ 0, { -242, -2800, 88 }, 0 }, // candle
	{ 0, { -112, -2930, 88 }, 256 }, // candle
	{ 0, { -2030, 64, 72 }, 512 }, // book
	{ 0, { -2160, 194, 72 }, 768 }, // book
	{ 0, { -2290, 64, 72 }, 0 }, // book
	{ 0, { -2160, -66, 72 }, 256 }, // book
	{ 0, { 930, 3056, 88 }, 512 }, // torch
	{ 0, { 800, 3186, 88 }, 768 }, // torch
	{ 0, { 670, 3056, 88 }, 0 }, // torch
	{ 0, { 800, 2926, 88 }, 256 }, // torch
	{ 1, { 1154, 512, 104 }, 512 }, // torch
	{ 1, { 1024, 642, 104 }, 768 }, // torch
	{ 1, { 894, 512, 104 }, 0 }, // torch
	{ 1, { 1024, 382, 104 }, 256 }, // torch
	{ 1, { 802, 48, -24 }, 512 }, // talltorch
	{ 1, { 672, 178, -24 }, 768 }, // talltorch
	{ 1, { 542, 48, -24 }, 0 }, // talltorch
	{ 1, { 672, -82, -24 }, 256 }, // talltorch
	{ 1, { 738, 48, -8 }, 512 }, // crossbow
	{ 1, { 608, 178, -8 }, 768 }, // crossbow
	{ 1, { 478, 48, -8 }, 0 }, // crossbow
	{ 1, { 608, -82, -8 }, 256 }, // crossbow
};
constexpr int look_frames = 8; // a look's frames: the map, fly, place, then save the last
bool props_mode = false;
bool props_flying = false; // F4 pressed since the last map
std::vector<uint8_t> pack; // the resource pack, read whole

} // namespace

namespace cg50 {
uint16_t * vram() { return screen; }
void update() {
	if (entered < 0 && game::current_level() == game::cathedral)
		entered = frame_no;
	if (props_mode && frame_no % look_frames == look_frames - 1) {
		char path[512];
		snprintf(path, sizeof path, "%s/prop%02d.ppm", out_dir, frame_no / look_frames);
		write_ppm(path);
	}
	for (int s : story_mode ? std::vector<int>(std::begin(story_saves), std::end(story_saves))
	                        : std::vector<int>(std::begin(saves), std::end(saves)))
		if (s == frame_no) {
			if (story_mode)
				printf("frame %d: story step %d\n", frame_no, game::story_step());
			char path[512];
			snprintf(path, sizeof path, "%s/frame%03d.ppm", out_dir, frame_no);
			write_ppm(path);
		}
	frame_no++;
	clock_us += 33333;
}
} // namespace cg50

namespace {
uint32_t keys() {
	if (props_mode) {
		const int i = frame_no / look_frames, f = frame_no % look_frames;
		if (i >= static_cast<int>(std::size(prop_looks)))
			return key_exit;
		const look & l = prop_looks[i];
		if (f == 0 && game::current_level() != l.level) {
			game::enter(l.level); // walking, at its start
			props_flying = false;
		}
		if (f == 1 && !props_flying) {
			props_flying = true;
			return key_mode; // fly
		}
		if (f == 3) {
			int32_t eye[3];
			for (int k = 0; k < 3; k++)
				eye[k] = l.eye[k] << 16;
			game::place(eye, l.yaw);
		}
		return 0;
	}
	for (const put & p : story_mode ? std::vector<put>(std::begin(story_puts), std::end(story_puts))
	                                : std::vector<put>(std::begin(puts_), std::end(puts_)))
		if (p.frame == frame_no) {
			int32_t eye[3];
			for (int i = 0; i < 3; i++)
				eye[i] = p.eye[i] << 16;
			game::place(eye, p.yaw);
		}
	held = 0;
	for (const step & s : story_mode ? std::vector<step>(std::begin(story_script), std::end(story_script))
	                                 : std::vector<step>(std::begin(script), std::end(script)))
		if (frame_no >= s.from && frame_no < s.to)
			held |= s.keys;
	return held;
}
} // namespace

namespace platform {
uint32_t actions() { return actions_of(keys()); }
uint32_t ticks() { return clock_us; }
uint32_t ticks_to_us(uint32_t t) { return t; }
const uint8_t * resource_index() { return pack.empty() ? nullptr : pack.data(); }
uint32_t free_ram() { return UINT32_MAX; }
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
	props_mode = argc > 7 && std::string(argv[7]) == "props";
	std::vector<uint8_t> island = host::read_file(argv[1]), island_hulls = host::read_file(argv[2]);
	std::vector<uint8_t> cathedral = host::read_file(argv[3]), cathedral_hulls = host::read_file(argv[4]);
	pack = host::read_file(argv[5]);
	if (!game::init({ island.data(), island_hulls.data() }, { cathedral.data(), cathedral_hulls.data() })) {
		fprintf(stderr, "a map or hull blob rejected (the wrong byte order for this CPU?)\n");
		return 1;
	}
	while (game::frame()) {
	}
	printf("%d frames, the cathedral entered at frame %d\n", frame_no, entered);
	if (story_mode || props_mode)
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
