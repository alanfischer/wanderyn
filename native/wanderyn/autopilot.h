// The autopilot: the whole game played by actions alone, as a player at the keys would. It turns
// toward a goal and runs at it, jumping when it stops getting anywhere. Its goals, from what
// game::autopilot_view shows: the oar by the lifeboat; Bob, kept near while he talks and walks;
// Jeff and Fred, the same; any darkling that comes near, struck with what it holds; the cellar,
// which takes it into the cathedral; there the crossbow, the golem, shot from a distance, the
// portal it leaves, and the credits, a press a screen. It counts time in 30ths of a second. It
// plays the game's ticks (each_tick, for game::drive), so that it plays the same game on every
// machine at any frame rate: the PC simulator's `play` mode (cg50/sim) and the GBA's demo ROM
// (gba/src/demo_gba.h, at the GBA's own speed), which both make demo videos and log the same
// lines (line()) each second of the game.
//
// Included by one file of a program alone.
#pragma once
#include <stdint.h>
#include <string.h>
#include <iterator>

#include "angle.h"
#include "game.h"
#include "hud.h"
#include "platform.h"
#include "story.h"

namespace autopilot {

using namespace platform;

constexpr int max_frames = 30 * 60 * 9; // 30ths of a second: then quit, wherever it is
const char * goal_name = ""; // what it is making for, for a log

namespace detail {

int32_t last_pos[3];
int credits_from = -1;
// Bob, followed to his end: where he was last seen alive, and how long since he fell.
int32_t bob_last[3];
int bob_seen = 0, bob_fell = -1;
constexpr int bob_watch = 120; // 30ths of a second to watch him fall before going on to Jeff
// Times below in 30ths of a second, the frames of a game at 30 fps.
int fight_frames = 0, ignore_foes_until = 0;
int stuck_frames = 0, stuck_calls = 0, unstick = 0, unstick_dir = 0, attack_wait = 0;
int last_frame = -1, calls = 0;
// Where it last backed off from, and how many times running since; and near enough to a
// waypoint: what a frame's run carries it past (about 11 map units a 30th), at least 20.
int32_t unstuck_at[3];
int unstick_tries = 0;
int near_waypoint = 20;
// How far off what it turns toward, or tilts toward, is near enough: half a frame's turn (half a
// turn a second, flight.h) or tilt (half that), and at least what 30 fps aims at; and how near
// facing a foe it closes in and strikes.
int near_yaw = 10, near_pitch = 8, facing = 24;

// Whether a count going down from was to now passed a multiple of n, now included and was not:
// where a count by 30ths that a frame of several steps past would have landed on one.
bool passed(int now, int was, int n) {
	const auto down = [n](int x) { return x >= 0 ? x / n : -((-x + n - 1) / n); };
	return down(was - 1) != down(now - 1);
}

int64_t dist_units(const int32_t a[3], const int32_t b[3]) { // across the ground, map units, rounded down
	const int64_t dx = (int64_t(a[0]) - b[0]) >> 16, dy = (int64_t(a[2]) - b[2]) >> 16;
	const uint64_t n = uint64_t(dx * dx + dy * dy);
	if (n >> 32) { // farther than 65536 units: not on these maps
		uint64_t r = 0;
		for (uint64_t bit = uint64_t(1) << 31; bit; bit >>= 1)
			if ((r + bit) * (r + bit) <= n)
				r += bit;
		return int64_t(r);
	}
	uint32_t r = 0; // in 32 bits, the GBA's: a 64-bit multiply is a call there
	for (uint32_t bit = 1u << 15; bit; bit >>= 1)
		if ((r + bit) * (r + bit) <= uint32_t(n))
			r += bit;
	return r;
}
// Actions that turn toward to and, if run, run at it once facing it.
uint32_t steer(const game::autopilot & v, const int32_t to[3], bool run) {
	const int want = yaw_of(int64_t(to[0]) - v.eye[0], int64_t(to[2]) - v.eye[2]);
	const int d = ((want - v.yaw + 512) & 1023) - 512; // -512 to 511
	uint32_t a = 0;
	if (d > near_yaw)
		a |= act_turn_left;
	else if (d < -near_yaw)
		a |= act_turn_right;
	if (run && (d < 0 ? -d : d) < 96)
		a |= act_forward;
	return a;
}
// The cathedral's ways, worked out from its BSP's standing hull (a walkable floor graph, searched
// breadth first): from the start down to the crossbow, from there south, up the stairs and along
// the upper floor to the golem's hall, and across it to the portal. Map units; the autopilot runs
// from one to the next.
struct waypoint {
	int16_t x, z;
};
const waypoint to_crossbow[] = { { -68, -68 }, { 60, 60 }, { 12, 116 }, { 12, 468 }, { -84, 564 }, { -244, 692 },
	                             { -588, 692 }, { -628, 660 }, { -908, 692 }, { -916, -364 }, { -796, -484 }, { -636, -484 },
	                             { -340, -212 }, { -340, -140 }, { -468, -12 }, { -548, -12 }, { -612, 52 } };
const waypoint to_golem[] = { { -548, -12 }, { -468, -12 }, { -340, -140 }, { -340, -1460 }, { -588, -1708 }, { -980, -1708 },
	                          { -1108, -1580 }, { -1108, -996 }, { -1332, -772 }, { -1332, -724 }, { -1284, -676 },
	                          { -1396, -556 }, { -1396, -308 }, { -1116, -28 }, { -1276, 132 }, { -1292, 268 },
	                          { -1300, 340 }, { -1396, 436 }, { -1396, 500 }, { -1444, 548 }, { -1424, 680 } };
const waypoint to_portal[] = { { -996, 996 }, { -1040, 1040 } };
// The island's shack, from outside: in at its doorway on the south side, to the sword by its west
// wall (the island BSP's standing hull, sliced at a walking height).
const waypoint to_sword[] = { { 2560, 120 }, { 2580, 272 }, { 2672, 272 } };
// The island's outpost, from the south: through the gap in its south wall (z -528, open for the
// standing hull from x 2212 to 2336), not into the wall on the way to Jeff and Fred inside.
const waypoint to_outpost[] = { { 2274, -620 }, { 2274, -470 } };
const waypoint * route = nullptr;
constexpr int max_taken = 8;
const waypoint * taken[max_taken]; // the routes taken so far
int num_taken = 0;
int route_len = 0, route_at = 0;
int32_t route_goal[3];
// The next waypoint of r (n long) to run to, from eye; the last once at its end.
const int32_t * along(const waypoint * r, int n, const int32_t eye[3]) {
	if (route != r) { // from its start; taken up again, from its nearest waypoint
		bool again = false;
		for (int i = 0; i < num_taken; i++)
			again |= taken[i] == r;
		if (!again && num_taken < max_taken)
			taken[num_taken++] = r;
		route = r, route_len = n, route_at = 0;
		int64_t best = INT64_MAX;
		for (int i = 0; again && i < n; i++) {
			const int64_t dx = r[i].x - (eye[0] >> 16), dy = r[i].z - (eye[2] >> 16);
			if (dx * dx + dy * dy < best)
				best = dx * dx + dy * dy, route_at = i;
		}
	}
	for (;;) {
		route_goal[0] = route[route_at].x << 16, route_goal[1] = eye[1], route_goal[2] = route[route_at].z << 16;
		const int64_t dx = (int64_t(route_goal[0]) - eye[0]) >> 16, dy = (int64_t(route_goal[2]) - eye[2]) >> 16;
		if (dx * dx + dy * dy > near_waypoint * near_waypoint || route_at == route_len - 1)
			return route_goal;
		route_at++;
	}
}
// Actions that tilt the view toward to, d map units off across the ground; or back to level, with
// no to.
uint32_t tilt(const game::autopilot & v, const int32_t * to, int64_t d) {
	int want = 0;
	if (to) {
		const int64_t up = (int64_t(to[1]) - v.eye[1]) >> 16;
		want = angle_of(d < 1 ? 1 : d, up);
		want = ((want + 512) & 1023) - 512;
	}
	const int dp = want - v.pitch;
	return dp > near_pitch ? act_look_up : dp < -near_pitch ? uint32_t(act_look_down) : 0u;
}

} // namespace detail

// The actions for the game's frame that starts frame_no 30ths of a second after the island's start.
uint32_t actions(int frame_no) {
	using namespace detail;
	const int dt = last_frame < 0 ? 1 : frame_no - last_frame; // 30ths since the frame before
	last_frame = frame_no;
	const int call = calls++;
	near_yaw = 256 * dt / 30 > 10 ? 256 * dt / 30 : 10;
	near_pitch = 128 * dt / 30 > 8 ? 128 * dt / 30 : 8;
	facing = near_yaw + 14;
	near_waypoint = 11 * dt > 20 ? 11 * dt : 20;
	game::autopilot v;
	game::autopilot_view(v);
	if (frame_no >= max_frames)
		return act_quit;
	if (game::in_credits()) { // a screen every second and a half, then out after the last
		if (credits_from < 0)
			credits_from = frame_no;
		const int t = frame_no - credits_from;
		constexpr int each = 45, screens = 6; // a press more, on the black after them, would start the game again
		return t >= 360 ? act_quit : t > 0 && t / each <= screens && t / each > (t - dt) / each ? uint32_t(act_attack) : 0u;
	}
	if (v.flying)
		return call % 2 ? uint32_t(act_fly) : 0u; // pressed every other frame till it walks
	const bool cathedral = game::current_level() == game::cathedral;
	const int32_t * goal = nullptr;
	int64_t stop = 40; // map units: near enough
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
		const int64_t up = (int64_t(v.foe[1]) - v.eye[1]) >> 16;
		// The golem can't be hurt till it has seen the player and roared: walk on till then.
		const bool asleep = v.foe_golem && v.step < story::GOLEM_ROAR;
		// A blow reaches 1.5 m from the player's chest (4 units under the eye) to the foe's.
		const int64_t cu = up + 4, reach2 = d * d + cu * cu;
		if (!asleep && frame_no >= ignore_foes_until && d < (bow ? 620 : 260) && up > (bow ? -140 : -80) && up < 80) {
			if ((fight_frames += dt) > 450) { // getting nowhere: leave it a while
				fight_frames = 0;
				ignore_foes_until = frame_no + 240;
			}
			// Up to it, but near it only once facing it: running while still turning, close in, went
			// round and round it. Bodies touch at about 32 apart.
			stop = bow ? 360 : 40;
			const int want = yaw_of(int64_t(v.foe[0]) - v.eye[0], int64_t(v.foe[2]) - v.eye[2]);
			const int dd = ((want - v.yaw + 512) & 1023) - 512;
			const bool close_in = !bow && d > stop && (d > 120 || (dd < 0 ? -dd : dd) < facing); // the crossbow: stand and shoot
			uint32_t a = steer(v, v.foe, close_in);
			const uint32_t t = bow ? tilt(v, v.foe, d) : tilt(v, nullptr, 0); // up at it to shoot; level to swing
			if (t && (a & act_forward)) // tilting, it looks rather than runs: the calculator's SHIFT, where it was written
				a = (a & ~act_forward) | act_look_up;
			a |= t;
			if ((attack_wait -= dt) <= 0 && (dd < 0 ? -dd : dd) < facing && !(a & (act_turn_left | act_turn_right)) &&
			    (bow ? d < 620 : reach2 < 54 * 54)) {
				a |= act_attack;
				attack_wait = 20;
			}
			goal_name = "foe";
			return a;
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
	if (!cathedral && goal && v.eye[2] < -540 * 65536 && goal[2] > -520 * 65536 && goal[0] < 2700 * 65536 &&
	    goal[0] > 1900 * 65536) {
		goal = along(to_outpost, std::size(to_outpost), v.eye), stop = 0; // into the outpost by its gate
	}
	goal_name = name;
	if (!goal)
		return 0;
	const int64_t d = dist_units(v.eye, goal);
	// Near enough to stand off: sooner by what a frame's run past a 30th's would carry it.
	if (d <= (stop > 0 ? stop + 11 * (dt - 1) : 0)) {
		stuck_frames = stuck_calls = 0;
		if (goal == bob_last) // Bob fallen: look down at him where he lies
			return steer(v, goal, false) | tilt(v, bob_last, d);
		if (d < 48 && dt > 1) // a long frame's run took it on till it touches whom it follows, in their way: back off
			return steer(v, goal, false) | act_back;
		return steer(v, goal, false); // there: face it
	}
	if (const uint32_t t = tilt(v, nullptr, 0)) // level the view again after a fight, then run
		return t | (steer(v, goal, false) & (act_turn_left | act_turn_right));
	// Not getting anywhere: back off to a side, and jump, a while.
	if (unstick > 0) {
		unstick -= dt;
		return (unstick_dir ? act_strafe_left : act_strafe_right) | (unstick > 8 ? act_back : act_forward) |
		       (passed(unstick, unstick + dt, 10) ? uint32_t(act_rise) : 0u);
	}
	uint32_t a = steer(v, goal, true);
	if (a & act_forward) {
		// Stuck: a unit or less a 30th for a fifth of a second, then the jump; the frames longer, a
		// quarter of a run or less for two of them, the first of a run from standing being short.
		const int was = stuck_frames;
		if (dist_units(v.eye, last_pos) < 3 * dt - 2)
			stuck_frames += dt, stuck_calls++;
		else
			stuck_frames = stuck_calls = 0;
		if (stuck_frames >= 6 && stuck_calls >= 2 && (was < 6 || stuck_calls == 2))
			a |= act_rise; // a jump first, once
		if (stuck_frames > 20 && stuck_calls >= 3) {
			// Stuck again where it backed off from last: back off longer, the other way.
			if (unstick_tries > 0 && dist_units(v.eye, unstuck_at) < 64) {
				unstick_tries = unstick_tries < 4 ? unstick_tries + 1 : 4;
				unstick_dir ^= 1;
			} else {
				unstick_tries = 1;
				unstick_dir = (frame_no / 7) & 1;
			}
			memcpy(unstuck_at, v.eye, sizeof unstuck_at);
			unstick = 24 * unstick_tries;
			stuck_frames = stuck_calls = 0;
		}
	}
	memcpy(last_pos, v.eye, sizeof last_pos);
	return a;
}

const char * second_goal = ""; // goal_name for the tick of the last whole second

// The actions for the game's next tick (game::drive), at its time in 30ths of a second.
inline uint32_t each_tick() {
	const uint32_t a = actions(static_cast<int>(game::ticks_run() * 3 / 2));
	if ((game::ticks_run() + 1) % 20 == 0)
		second_goal = goal_name;
	return a;
}

// What a run logs after a whole second of the game, into out (room for 160): the tick, the
// world's hash after it, and where the game and the autopilot were then. False if no second has passed
// since the last line (*last, the tick it logged).
inline bool line(char * out, uint32_t * last) {
	const game::second & v = game::last_second();
	const uint32_t tick = v.tick;
	const uint64_t h = v.hash;
	if (tick == *last)
		return false;
	*last = tick;
	char num[12], hex[17];
	for (int i = 0; i < 16; i++)
		hex[i] = "0123456789abcdef"[(h >> (60 - 4 * i)) & 15];
	hex[16] = 0;
	char * p = hud::cat(hud::cat(out, "tick "), hud::utoa(tick, num));
	p = hud::cat(hud::cat(p, ": "), hex);
	p = hud::cat(hud::cat(p, " level "), hud::utoa(v.level, num));
	p = hud::cat(hud::cat(p, " step "), story::Step_names[v.step]);
	p = hud::cat(hud::cat(p, " goal "), second_goal);
	p = hud::cat(hud::cat(p, " held "), v.held ? v.held : "-");
	p = hud::cat(p, " at");
	for (int i = 0; i < 3; i++) {
		const int32_t c = v.eye[i] >> 16;
		p = hud::cat(hud::cat(p, c < 0 ? " -" : " "), hud::utoa(static_cast<uint32_t>(c < 0 ? -c : c), num));
	}
	hud::cat(hud::cat(p, " yaw "), hud::utoa(v.yaw, num));
	return true;
}

} // namespace autopilot
