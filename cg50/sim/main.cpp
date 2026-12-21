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
// up and fights the golem with it.
//
//   cg50_sim ISLAND.bin ISLAND_HULLS.bin CATHEDRAL.bin CATHEDRAL_HULLS.bin RESOURCES.res OUTDIR [story|props|darklings|crossbow|golem]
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

// The darklings' script, walking: to the oar by the lifeboat, then east of the darkling at
// (-1920, -1024) that goes for the player, facing it; then swings as it comes.
const step darkling_script[] = {
	{ 200, 201, key_attack }, { 220, 221, key_attack }, { 240, 241, key_attack }, { 260, 261, key_attack },
	{ 280, 281, key_attack }, { 300, 301, key_attack }, { 320, 321, key_attack }, { 340, 341, key_attack },
	{ 360, 361, key_attack }, { 380, 381, key_attack }, { 400, 401, key_attack }, { 420, 421, key_attack },
	{ 600, 601, key_exit },
};
const put darkling_puts[] = {
	{ 20, { 512, -3264, 120 }, 0 }, // on the oar
	{ 60, { -1760, -1024, 200 }, 512 }, // four metres east of the darkling, facing it
	{ 75, { -1767, -960, 140 }, 768 }, // back a step, facing south: where it landed
};
const int darkling_saves[] = { 30, 61, 63, 65, 67, 70, 78, 84, 90, 100, 110, 125, 140, 160, 200, 205, 225, 300 };
bool darkling_mode = false;

// The crossbow's script, walking, in the cathedral: onto the crossbow, then a bolt down the nave
// and another at the wall beside it.
const step crossbow_script[] = {
	{ 20, 21, key_attack }, { 40, 52, key_left }, { 60, 61, key_attack }, { 100, 101, key_exit },
};
const put crossbow_puts[] = {
	{ 5, { 608, 48, 40 }, 0 }, // on the crossbow
};
const int crossbow_saves[] = { 15, 21, 23, 25, 27, 30, 34, 38, 61, 62, 63, 64, 66, 70 };
bool crossbow_mode = false;

// The golem's script, walking, in the cathedral: picks up the crossbow, stands 14 m south of
// the golem facing it, then 9 m away, where it roars and throws; then bolts at it, one every
// two-thirds of a second, till it falls; then into the portal it leaves, and through the credits.
const step golem_script[] = {
	{ 170, 171, key_attack }, { 190, 191, key_attack }, { 210, 211, key_attack }, { 230, 231, key_attack },
	{ 250, 251, key_attack }, { 270, 271, key_attack }, { 290, 291, key_attack }, { 310, 311, key_attack },
	{ 330, 331, key_attack }, { 350, 351, key_attack }, { 370, 371, key_attack }, { 390, 391, key_attack },
	// The credits, a screen at a time.
	{ 470, 471, key_attack }, { 510, 511, key_attack }, { 550, 551, key_attack }, { 590, 591, key_attack },
	{ 630, 631, key_attack }, { 670, 671, key_attack },
	{ 740, 741, key_exit },
};
const put golem_puts[] = {
	{ 5, { 608, 48, 40 }, 0 }, // on the crossbow
	{ 20, { 1424, 480, 530 }, 256 }, // 14 m south of the golem, facing it
	{ 60, { 1424, 680, 530 }, 256 }, // 9 m: it roars
	{ 420, { 1040, 960, 530 }, 256 }, // into the portal it left
};
const int golem_saves[] = { 30, 70, 100, 130, 160, 172, 176, 200, 240, 300, 380, 410, 430, 468, 500, 540, 580,
	                        620, 660, 690, 735 };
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


// The `play` mode: the whole game played by an autopilot that holds keys alone, as a player would:
// it turns toward a goal with the arrows and runs at it, jumping when it stops getting anywhere.
// Its goals, from what game::autopilot_view shows: the oar by the lifeboat; Bob, kept near while
// he talks and walks; Jeff and Fred, the same; any darkling that comes near, struck with what it
// holds; the cellar, which takes it into the cathedral; there the crossbow, the golem, shot from a
// distance, the portal it leaves, and the credits, a key a screen.
bool play_mode = false;
constexpr int play_max_frames = 30 * 60 * 9;
int32_t last_pos[3];
int credits_from = -1;
// Bob, followed to his end: where he was last seen alive, and how long since he fell.
int32_t bob_last[3];
int bob_seen = 0, bob_fell = -1;
constexpr int bob_watch = 120; // frames to watch him fall before going on to Jeff
int fight_frames = 0, ignore_foes_until = 0;
int stuck_frames = 0, unstick = 0, unstick_dir = 0, attack_wait = 0;
int64_t dist_units(const int32_t a[3], const int32_t b[3]) { // across the ground, map units
	const int64_t dx = (int64_t(a[0]) - b[0]) >> 16, dy = (int64_t(a[1]) - b[1]) >> 16;
	int64_t r = 0;
	while ((r + 1) * (r + 1) <= dx * dx + dy * dy)
		r++;
	return r;
}
// Keys that turn toward to and, if run, run at it once facing it.
uint32_t steer(const game::autopilot & v, const int32_t to[3], bool run) {
	const int want = angle_of(int64_t(to[0]) - v.eye[0], int64_t(to[1]) - v.eye[1]);
	const int d = ((want - v.yaw + 512) & 1023) - 512; // -512 to 511
	uint32_t k = 0;
	if (d > 10)
		k |= key_left;
	else if (d < -10)
		k |= key_right;
	if (run && (d < 0 ? -d : d) < 96)
		k |= key_up;
	return k;
}
// The cathedral's ways, worked out from its BSP's standing hull (a walkable floor graph, searched
// breadth first): from the start down to the crossbow, from there south, up the stairs and along
// the upper floor to the golem's hall, and across it to the portal. Map units; the autopilot runs
// from one to the next.
struct waypoint {
	int16_t x, y;
};
const waypoint to_crossbow[] = { { 68, -68 }, { -60, 60 }, { -12, 116 }, { -12, 468 }, { 84, 564 }, { 244, 692 },
	                             { 588, 692 }, { 628, 660 }, { 908, 692 }, { 916, -364 }, { 796, -484 }, { 636, -484 },
	                             { 340, -212 }, { 340, -140 }, { 468, -12 }, { 548, -12 }, { 612, 52 } };
const waypoint to_golem[] = { { 548, -12 }, { 468, -12 }, { 340, -140 }, { 340, -1460 }, { 588, -1708 }, { 980, -1708 },
	                          { 1108, -1580 }, { 1108, -996 }, { 1332, -772 }, { 1332, -724 }, { 1284, -676 },
	                          { 1396, -556 }, { 1396, -308 }, { 1116, -28 }, { 1276, 132 }, { 1292, 268 },
	                          { 1300, 340 }, { 1396, 436 }, { 1396, 500 }, { 1444, 548 }, { 1424, 680 } };
const waypoint to_portal[] = { { 996, 996 }, { 1040, 1040 } };
// The island's shack, from outside: in at its doorway on the south side, to the sword by its west
// wall (the island BSP's standing hull, sliced at a walking height).
const waypoint to_sword[] = { { -2560, 120 }, { -2580, 272 }, { -2672, 272 } };
// The island's outpost, from the south: through the gap in its south wall (y -528, open for the
// standing hull from x -2336 to -2212), not into the wall on the way to Jeff and Fred inside.
const waypoint to_outpost[] = { { -2274, -620 }, { -2274, -470 } };
const waypoint * route = nullptr;
int route_len = 0, route_at = 0;
int32_t route_goal[3];
// The next waypoint of r (n long) to run to, from eye; null once at its end.
const int32_t * along(const waypoint * r, int n, const int32_t eye[3]) {
	if (route != r) {
		route = r, route_len = n, route_at = 0;
	}
	for (;;) {
		route_goal[0] = route[route_at].x << 16, route_goal[1] = route[route_at].y << 16, route_goal[2] = eye[2];
		const int64_t dx = (int64_t(route_goal[0]) - eye[0]) >> 16, dy = (int64_t(route_goal[1]) - eye[1]) >> 16;
		if (dx * dx + dy * dy > 20 * 20 || route_at == route_len - 1)
			return route_goal;
		route_at++;
	}
}
// Keys that tilt the view toward to, d map units off across the ground; or back to level, with
// no to. While SHIFT is held the arrows look rather than run, so this is only while fighting.
uint32_t tilt(const game::autopilot & v, const int32_t * to, int64_t d) {
	int want = 0;
	if (to) {
		const int64_t up = (int64_t(to[0 + 2]) - v.eye[2]) >> 16;
		want = angle_of(d < 1 ? 1 : d, up);
		want = ((want + 512) & 1023) - 512;
	}
	const int dp = want - v.pitch;
	return dp > 8 ? key_shift | key_up : dp < -8 ? key_shift | key_down : 0;
}
const char * goal_name = "";
uint32_t play_keys() {
	game::autopilot v;
	game::autopilot_view(v);
	if (frame_no >= play_max_frames)
		return key_exit;
	if (game::in_credits()) { // a screen every second and a half, then out after the last
		if (credits_from < 0)
			credits_from = frame_no;
		const int t = frame_no - credits_from;
		return t >= 360 ? key_exit : t > 0 && t % 45 == 0 ? key_attack : 0;
	}
	if (v.flying)
		return frame_no % 2 ? key_mode : 0;
	const bool cathedral = game::current_level() == game::cathedral;
	const int32_t * goal = nullptr;
	int64_t stop = 40; // map units: near enough
	bool face_only = false;
	const char * name = "";
	// Bob: followed while he lives, the darklings left to him; then watched a while where he fell.
	if (!cathedral && v.held) {
		if (v.present[story::BOB]) {
			memcpy(bob_last, v.actor[story::BOB], sizeof bob_last);
			bob_seen = 1;
		} else if (bob_seen && bob_fell < 0) {
			bob_fell = frame_no;
		}
	}
	const bool following_bob = !cathedral && (v.present[story::BOB] || (bob_fell >= 0 && frame_no - bob_fell < bob_watch));
	// A darkling or the golem near: fight it with what is held.
	if (v.has_foe && v.held && !following_bob) {
		const int64_t d = dist_units(v.eye, v.foe);
		const bool bow = strcmp(v.held, "Crossbow") == 0;
		const int64_t up = (int64_t(v.foe[2]) - v.eye[2]) >> 16;
		// The golem can't be hurt till it has seen the player and roared: walk on till then.
		const bool asleep = v.foe_golem && v.step < story::GOLEM_ROAR;
		// A blow reaches 1.5 m from the player's chest (4 units under the eye) to the foe's.
		const int64_t cu = up + 4, reach2 = d * d + cu * cu;
		if (!asleep && frame_no >= ignore_foes_until && d < (bow ? 620 : 260) && up > (bow ? -140 : -80) && up < 80) {
			if (++fight_frames > 450) { // getting nowhere: leave it a while
				fight_frames = 0;
				ignore_foes_until = frame_no + 240;
			}
			name = "foe";
			goal = v.foe;
			// Up to it, but near it only once facing it: running while still turning, close in, went
			// round and round it. Bodies touch at about 32 apart.
			stop = bow ? 360 : 40;
			const int want = angle_of(int64_t(v.foe[0]) - v.eye[0], int64_t(v.foe[1]) - v.eye[1]);
			const int dd = ((want - v.yaw + 512) & 1023) - 512;
			const bool close_in = !bow && d > stop && (d > 120 || (dd < 0 ? -dd : dd) < 24); // the crossbow: stand and shoot
			uint32_t k = steer(v, v.foe, close_in);
			k |= bow ? tilt(v, v.foe, d) : tilt(v, nullptr, 0); // up at it to shoot; level to swing
			if (--attack_wait <= 0 && (dd < 0 ? -dd : dd) < 24 && !(k & (key_left | key_right)) && (bow ? d < 620 : reach2 < 54 * 54)) {
				k |= key_attack;
				attack_wait = 20;
			}
			goal_name = name;
			return k;
		}
	}
	if (!cathedral) {
		if (!v.held && v.has_oar) {
			goal = v.oar, stop = 0, name = "oar";
		} else if (following_bob) {
			goal = v.present[story::BOB] ? v.actor[story::BOB] : bob_last, stop = 110, name = "bob";
		} else if (v.step >= story::JEFF_FRED_WALK_TO_POINT_1 && (!v.held || strcmp(v.held, "Sword") != 0) && v.has_sword) {
			goal = along(to_sword, std::size(to_sword), v.eye), stop = 0, name = "sword"; // Jeff has told of it: to the shack for it
		} else if (v.step < story::JEFF_FRED_WALK_TO_POINT_3 && v.present[story::JEFF]) {
			goal = v.actor[story::JEFF], stop = v.step == story::JEFF_WAIT_FOR_PLAYER_1 || v.step == story::JEFF_WAIT_FOR_WEAPON ? 60 : 110, name = "jeff";
		} else if (v.has_point[story::LOAD_LEVEL_2]) {
			goal = v.point[story::LOAD_LEVEL_2], stop = 0, name = "cellar";
		}
	} else {
		if ((!v.held || strcmp(v.held, "Crossbow") != 0) && v.has_crossbow) {
			goal = along(to_crossbow, std::size(to_crossbow), v.eye), stop = 0, name = "crossbow";
		} else if (v.step < story::GOLEM_DEAD) {
			goal = along(to_golem, std::size(to_golem), v.eye), stop = 0, name = "golem";
		} else {
			goal = along(to_portal, std::size(to_portal), v.eye), stop = 0, name = "portal";
		}
	}
	fight_frames = 0;
	if (!cathedral && goal && v.eye[1] < -540 * 65536 && goal[1] > -520 * 65536 && goal[0] > -2700 * 65536 &&
	    goal[0] < -1900 * 65536) {
		goal = along(to_outpost, std::size(to_outpost), v.eye), stop = 0; // into the outpost by its gate
	}
	goal_name = name;
	if (!goal)
		return 0;
	const int64_t d = dist_units(v.eye, goal);
	if (d <= stop) {
		stuck_frames = 0;
		if (goal == bob_last) // Bob fallen: look down at him where he lies
			return steer(v, goal, false) | tilt(v, bob_last, d);
		return steer(v, goal, false); // there: face it
	}
	(void)face_only;
	if (const uint32_t t = tilt(v, nullptr, 0)) // level the view again after a fight, then run
		return t | (steer(v, goal, false) & (key_left | key_right));
	// Not getting anywhere with the key held: back off to a side, and jump, a while.
	if (unstick > 0) {
		unstick--;
		return (unstick_dir ? key_strafe_l : key_strafe_r) | (unstick > 8 ? key_down : key_up) | (unstick % 10 == 0 ? key_rise : 0);
	}
	uint32_t k = steer(v, goal, true);
	if (k & key_up) {
		if (dist_units(v.eye, last_pos) < 1)
			stuck_frames++;
		else
			stuck_frames = 0;
		if (stuck_frames == 6)
			k |= key_rise; // a jump first
		if (stuck_frames > 20) {
			unstick = 24;
			unstick_dir = (frame_no / 7) & 1;
			stuck_frames = 0;
		}
	}
	memcpy(last_pos, v.eye, sizeof last_pos);
	return k;
}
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
	frame_no++;
	clock_us += 33333;
}
} // namespace cg50

namespace {
uint32_t keys() {
	if (play_mode) {
		const uint32_t k = play_keys();
		if (frame_no % (getenv("SIM_LOG_EVERY") ? atoi(getenv("SIM_LOG_EVERY")) : 30) == 0) {
			game::autopilot v;
			game::autopilot_view(v);
			char dk[32];
			game::darklings(dk, sizeof dk);
			printf("frame %d: level %d step %s goal %s at %d %d %d yaw %d pitch %d held %s darklings %s\n", frame_no,
			       game::current_level(), story::Step_names[v.step], goal_name, v.eye[0] >> 16, v.eye[1] >> 16,
			       v.eye[2] >> 16, v.yaw, v.pitch, v.held ? v.held : "-", dk);
		}
		return k;
	}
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
	if ((crossbow_mode || golem_mode) && frame_no == 0)
		game::enter(game::cathedral);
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
uint32_t actions() { return actions_of(keys()); }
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
	if (story_mode || play_mode || props_mode || darkling_mode || crossbow_mode || golem_mode)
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
