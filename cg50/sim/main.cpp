// The game on a PC, as the calculator runs it: platform.h through cg50.cpp, with a 396 x 224 VRAM
// in memory, a scripted walk and flight for the keys and a clock that moves 1/30 s a frame. It
// writes the frames the script marks as PPM files, so the calculator's screen can be checked
// without the calculator, and then the walk's checks
// (walk::script_hash, the GBA walk's WALK_HASH) on each map. Built big-endian too (Makefile's
// `sim-be`, under qemu), to check the --big-endian blobs draw the same pixels and walk the same
// steps.
//
// The script starts on the island, walks and flies, then flies into the island's way into the
// cathedral (the story's LoadLevel2) and walks the cathedral. With a last argument of `story`, it plays
// the soldiers' part instead: flying, it watches Bob talk and walk off, then Jeff and Fred. With
// `props`, it flies to look at each kind of prop on each map. With `darklings`, it walks: picks up
// the oar, stands near a darkling that waits for the player, and fights it when it comes. With
// `crossbow`, it picks up the cathedral's crossbow and fires two bolts; with `golem`, it picks it
// up and fights the golem with it. With `ticks`, it stands still where a darkling comes for it
// (`ticks golem`: before the golem, which throws rocks), for 1200 ticks of the world, and prints
// the world's hash after each frame's last tick: the same at any frame rate. SIM_FRAME_US sets the
// frame's length (1/30 s); with SIM_JITTER each frame is from half that to half as long again.
//
//   cg50_sim ISLAND.bin ISLAND_HULLS.bin CATHEDRAL.bin CATHEDRAL_HULLS.bin RESOURCES.res OUTDIR [story|props|darklings|crossbow|golem|ticks [golem]]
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
#include "angle.h"
#include "story.h"
#include "autopilot.h"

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
	key_exit = 1u << 13, // EXIT
	key_mode = 1u << 14, // F4
	key_walk = 1u << 15, // ALPHA
	key_attack = 1u << 16, // 5
	key_view4 = 1u << 17, // F5
	key_clock = 1u << 18, // F6
	key_light = 1u << 19, // OPTN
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
	c.five = k & key_attack;
	c.f1 = k & key_view1;
	c.f2 = k & key_view2;
	c.f3 = k & key_view3;
	c.f4 = k & key_mode;
	c.f5 = k & key_view4;
	c.f6 = k & key_clock;
	c.optn = k & key_light;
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
	{ 96, { -1000, 150, 3260 }, 0 },
};
const int saves[] = { 9, 39, 74, 94, 97, 110, 125, 141, 144, 160, 190, 204 };

// The story's script: fly (F4), then watch from where the puts put the camera.
const step story_script[] = {
	{ 0, 1, key_mode },
	{ 3600, 3601, key_exit },
};
const put story_puts[] = {
	{ 2, { -40, 60, -2768 }, 768 }, // east of Bob, facing Bob: the talk, then the run past
	{ 560, { -330, 60, -2600 }, 956 }, // by Bob's first point
	{ 1300, { 2230, 60, -420 }, 535 }, // by Jeff and Fred: they take turns
	{ 2360, { 2672, 60, 272 }, 0 }, // over the sword in the shack, which Jeff told of: it is the player's
	{ 2380, { 2170, 60, -830 }, 756 }, // by their first points, near enough to send them off
};
const int story_saves[] = { 20, 300, 600, 700, 900, 1320, 1400, 1600, 1900, 2200, 2300, 2400, 2470, 2600, 3000, 3500 };
bool story_mode = false;

// The darklings' script, walking: to the oar by the lifeboat, then east of the darkling at
// x 1920, z -1024 that goes for the player, facing it; then swings as it comes.
const step darkling_script[] = {
	{ 200, 201, key_attack }, { 220, 221, key_attack }, { 240, 241, key_attack }, { 260, 261, key_attack },
	{ 280, 281, key_attack }, { 300, 301, key_attack }, { 320, 321, key_attack }, { 340, 341, key_attack },
	{ 360, 361, key_attack }, { 380, 381, key_attack }, { 400, 401, key_attack }, { 420, 421, key_attack },
	{ 600, 601, key_exit },
};
const put darkling_puts[] = {
	{ 20, { -512, 120, -3264 }, 256 }, // on the oar
	{ 60, { 1760, 200, -1024 }, 768 }, // four metres east of the darkling, facing it
	{ 75, { 1767, 140, -960 }, 0 }, // back a step, facing south: where it landed
};
const int darkling_saves[] = { 30, 61, 63, 65, 67, 70, 78, 84, 90, 100, 110, 125, 140, 160, 200, 205, 225, 300 };
bool darkling_mode = false;

// The crossbow's script, walking, in the cathedral: onto the crossbow, then a bolt down the nave
// and another at the wall beside it.
const step crossbow_script[] = {
	{ 20, 21, key_attack }, { 40, 52, key_left }, { 60, 61, key_attack }, { 100, 101, key_exit },
};
const put crossbow_puts[] = {
	{ 5, { -608, 40, 48 }, 256 }, // on the crossbow
};
const int crossbow_saves[] = { 15, 21, 23, 25, 27, 30, 34, 38, 61, 62, 63, 64, 66, 70 };
bool crossbow_mode = false;

// The golem's script, walking, in the cathedral: picks up the crossbow, stands 14 m south of
// the golem facing it, then 9 m away, where it roars and throws; then bolts at it, one every
// two-thirds of a second, till it falls; then into the portal it leaves, and through the credits,
// and a press on the black after them, which starts the game again on the island.
const step golem_script[] = {
	{ 170, 171, key_attack }, { 190, 191, key_attack }, { 210, 211, key_attack }, { 230, 231, key_attack },
	{ 250, 251, key_attack }, { 270, 271, key_attack }, { 290, 291, key_attack }, { 310, 311, key_attack },
	{ 330, 331, key_attack }, { 350, 351, key_attack }, { 370, 371, key_attack }, { 390, 391, key_attack },
	// The credits, a screen at a time.
	{ 470, 471, key_attack }, { 510, 511, key_attack }, { 550, 551, key_attack }, { 590, 591, key_attack },
	{ 630, 631, key_attack }, { 670, 671, key_attack },
	{ 740, 741, key_attack },
	{ 800, 801, key_exit },
};
const put golem_puts[] = {
	{ 5, { -608, 40, 48 }, 256 }, // on the crossbow
	{ 20, { -1424, 530, 480 }, 512 }, // 14 m south of the golem, facing it
	{ 60, { -1424, 530, 680 }, 512 }, // 9 m: it roars
	{ 420, { -1040, 530, 960 }, 512 }, // into the portal it left
};
const int golem_saves[] = { 30, 70, 100, 130, 160, 172, 176, 200, 240, 300, 380, 410, 430, 468, 500, 540, 580,
	                        620, 660, 690, 735, 745, 795 };
bool golem_mode = false;

// One of the tables above, end to end.
template <typename T> struct table {
	const T * first;
	const T * last;
	const T * begin() const { return first; }
	const T * end() const { return last; }
};
template <typename T, size_t N> table<T> all(const T (&a)[N]) { return { a, a + N }; }

// The run's script: its keys, where the camera is put, and the frames saved.
struct run_script {
	table<step> steps;
	table<put> puts;
	table<int> saves;
} run = { all(script), all(puts_), all(saves) };

// The props' script: for each, the map, then (flying) the camera a few metres from it.
struct look {
	int level;
	int32_t eye[3];
	int yaw;
};
const look prop_looks[] = {
	{ 0, { 2542, 104, 272 }, 768 }, // sword
	{ 0, { 2672, 104, 402 }, 0 }, // sword
	{ 0, { 2802, 104, 272 }, 256 }, // sword
	{ 0, { 2672, 104, 142 }, 512 }, // sword
	{ 0, { -882, 40, 2208 }, 768 }, // talltorch
	{ 0, { -752, 40, 2338 }, 0 }, // talltorch
	{ 0, { -622, 40, 2208 }, 256 }, // talltorch
	{ 0, { -752, 40, 2078 }, 512 }, // talltorch
	{ 0, { -868, -66, -3424 }, 768 }, // lifeboat
	{ 0, { -608, -66, -3164 }, 0 }, // lifeboat
	{ 0, { -348, -66, -3424 }, 256 }, // lifeboat
	{ 0, { -608, -66, -3684 }, 512 }, // lifeboat
	{ 0, { -642, -6, -3264 }, 768 }, // oar
	{ 0, { -512, -6, -3134 }, 0 }, // oar
	{ 0, { -382, -6, -3264 }, 256 }, // oar
	{ 0, { -512, -6, -3394 }, 512 }, // oar
	{ 0, { -18, 88, -2800 }, 768 }, // candle
	{ 0, { 112, 88, -2670 }, 0 }, // candle
	{ 0, { 242, 88, -2800 }, 256 }, // candle
	{ 0, { 112, 88, -2930 }, 512 }, // candle
	{ 0, { 2030, 72, 64 }, 768 }, // book
	{ 0, { 2160, 72, 194 }, 0 }, // book
	{ 0, { 2290, 72, 64 }, 256 }, // book
	{ 0, { 2160, 72, -66 }, 512 }, // book
	{ 0, { -930, 88, 3056 }, 768 }, // torch
	{ 0, { -800, 88, 3186 }, 0 }, // torch
	{ 0, { -670, 88, 3056 }, 256 }, // torch
	{ 0, { -800, 88, 2926 }, 512 }, // torch
	{ 1, { -1154, 104, 512 }, 768 }, // torch
	{ 1, { -1024, 104, 642 }, 0 }, // torch
	{ 1, { -894, 104, 512 }, 256 }, // torch
	{ 1, { -1024, 104, 382 }, 512 }, // torch
	{ 1, { -802, -24, 48 }, 768 }, // talltorch
	{ 1, { -672, -24, 178 }, 0 }, // talltorch
	{ 1, { -542, -24, 48 }, 256 }, // talltorch
	{ 1, { -672, -24, -82 }, 512 }, // talltorch
	{ 1, { -738, -8, 48 }, 768 }, // crossbow
	{ 1, { -608, -8, 178 }, 0 }, // crossbow
	{ 1, { -478, -8, 48 }, 256 }, // crossbow
	{ 1, { -608, -8, -82 }, 512 }, // crossbow
};
constexpr int look_frames = 8; // a look's frames: the map, fly, place, then save the last
bool props_mode = false;
bool props_flying = false; // F4 pressed since the last map
std::vector<uint8_t> pack; // the resource pack, read whole


// The `ticks` mode: put at frame 0, before the first tick, then no keys.
const put ticks_darkling_puts[] = { { 0, { 1760, 200, -1024 }, 768 } };
const put ticks_golem_puts[] = { { 0, { -1424, 530, 680 }, 512 } };
bool ticks_mode = false, ticks_golem = false;
uint32_t frame_len_us = 33333, jitter_seed = 0;
uint32_t last_tick_logged = 0;

// The `play` mode: the whole game played by the autopilot (native/wanderyn/autopilot.h, the GBA demo's
// too), its goal logged; sim/demo.sh makes a video of it.
bool play_mode = false;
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
	if (golem_mode && frame_no % 10 == 0) {
		int32_t health;
		const char * what = game::golem(health);
		printf("frame %d: golem %s %d story step %d\n", frame_no, what ? what : "-", health, game::story_step());
	}
	if (darkling_mode && frame_no % 10 == 0) {
		char what[32];
		game::darklings(what, sizeof what);
		printf("frame %d: darklings %s\n", frame_no, what);
	}
	if (getenv("SIM_EVERY_FRAME")) { // every frame, as video%05d.ppm, for a video of the run
		char path[512];
		snprintf(path, sizeof path, "%s/video%05d.ppm", out_dir, frame_no);
		write_ppm(path);
	}
	for (int s : run.saves)
		if (s == frame_no) {
			if (story_mode)
				printf("frame %d: story step %d\n", frame_no, game::story_step());
			char path[512];
			snprintf(path, sizeof path, "%s/frame%03d.ppm", out_dir, frame_no);
			write_ppm(path);
		}
	if (play_mode) {
		char line[160];
		if (autopilot::line(line, &last_tick_logged))
			printf("%s\n", line);
	}
	if (ticks_mode && game::ticks_run() != last_tick_logged) {
		last_tick_logged = game::ticks_run();
		printf("tick %u: %016llx\n", last_tick_logged, static_cast<unsigned long long>(game::world_hash()));
	}
	frame_no++;
	uint32_t len = frame_len_us;
	if (jitter_seed) {
		jitter_seed = jitter_seed * 1103515245u + 12345u;
		len = frame_len_us / 2 + (jitter_seed >> 8) % (frame_len_us + 1);
	}
	clock_us += len;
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
	if ((crossbow_mode || golem_mode || ticks_golem) && frame_no == 0)
		game::enter(game::cathedral);
	if (ticks_mode && game::ticks_run() >= 1200)
		return key_exit;
	for (const put & p : run.puts)
		if (p.frame == frame_no) {
			int32_t eye[3];
			for (int i = 0; i < 3; i++)
				eye[i] = p.eye[i] << 16;
			game::place(eye, p.yaw);
		}
	held = 0;
	for (const step & s : run.steps)
		if (frame_no >= s.from && frame_no < s.to)
			held |= s.keys;
	return held;
}
} // namespace

namespace platform {
uint32_t actions() {
	if (!play_mode)
		return actions_of(keys());
	game::drive(autopilot::each_tick); // the frame's own keys: none
	return 0;
}
uint32_t ticks() { return clock_us; }
uint32_t ticks_to_us(uint32_t t) { return t; }
const uint8_t * resource_index() { return pack.empty() ? nullptr : pack.data(); }
uint32_t free_ram() { return UINT32_MAX; }
void free_resource(const uint8_t *) {} // load_resource's are the pack's own bytes
void fast_clock(bool) {}
int clock_mhz() { return 0; }
const uint8_t * load_resource(const resources::entry & e) {
	return e.offset + e.size <= pack.size() ? pack.data() + e.offset : nullptr;
}
} // namespace platform

int main(int argc, char ** argv) {
	if (argc < 7) {
		fprintf(stderr, "usage: %s ISLAND.bin ISLAND_HULLS.bin CATHEDRAL.bin CATHEDRAL_HULLS.bin RESOURCES.res OUTDIR [story|props|darklings|crossbow|golem]\n",
		    argv[0]);
		return 2;
	}
	out_dir = argv[6];
	story_mode = argc > 7 && std::string(argv[7]) == "story";
	props_mode = argc > 7 && std::string(argv[7]) == "props";
	darkling_mode = argc > 7 && std::string(argv[7]) == "darklings";
	crossbow_mode = argc > 7 && std::string(argv[7]) == "crossbow";
	golem_mode = argc > 7 && std::string(argv[7]) == "golem";
	play_mode = argc > 7 && std::string(argv[7]) == "play";
	ticks_mode = argc > 7 && std::string(argv[7]) == "ticks";
	ticks_golem = ticks_mode && argc > 8 && std::string(argv[8]) == "golem";
	if (getenv("SIM_FRAME_US"))
		frame_len_us = static_cast<uint32_t>(atoi(getenv("SIM_FRAME_US")));
	if (getenv("SIM_JITTER"))
		jitter_seed = 1;
	if (ticks_mode)
		run = { {}, ticks_golem ? all(ticks_golem_puts) : all(ticks_darkling_puts), {} };
	if (play_mode)
		run = { {}, {}, {} };
	if (story_mode)
		run = { all(story_script), all(story_puts), all(story_saves) };
	else if (darkling_mode)
		run = { all(darkling_script), all(darkling_puts), all(darkling_saves) };
	else if (crossbow_mode)
		run = { all(crossbow_script), all(crossbow_puts), all(crossbow_saves) };
	else if (golem_mode)
		run = { all(golem_script), all(golem_puts), all(golem_saves) };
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
	if (story_mode || play_mode || props_mode || darkling_mode || crossbow_mode || golem_mode || ticks_mode)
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
