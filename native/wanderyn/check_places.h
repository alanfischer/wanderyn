// Where the checks' scripts put the camera and which frames they save: one copy, for the GBA's
// check (gba/src/check_gba.h) and the calculator's simulator (cg50/sim/main.cpp), whose runs are
// held against each other. The keys, each device's own, are theirs. Eyes in map units, yaws 1024 to
// a turn, in Godot's axes.
#pragma once
#include <stdint.h>

namespace places {

struct put {
	int frame;
	int32_t eye[3]; // map units
	int yaw;
};

// The walk: the island's north end, by the way into the cathedral, facing it.
const put walk_puts[] = {
	{ 96, { -1000, 150, 3260 }, 0 },
};
const int walk_saves[] = { 9, 39, 74, 94, 97, 110, 125, 141, 144, 160, 190, 204 };

// The story, flying: where it is watched from.
const put story_puts[] = {
	{ 2, { -40, 60, -2768 }, 768 }, // east of Bob, facing Bob: the talk, then the run past
	{ 560, { -330, 60, -2600 }, 956 }, // by Bob's first point
	{ 1300, { 2230, 60, -420 }, 535 }, // by Jeff and Fred: they take turns
	{ 2360, { 2672, 60, 272 }, 0 }, // over the sword in the shack, which Jeff told of: it is the player's
	{ 2380, { 2170, 60, -830 }, 756 }, // by their first points, near enough to send them off
};
const int story_saves[] = { 20, 300, 600, 700, 900, 1320, 1400, 1600, 1900, 2200, 2300, 2400, 2470, 2600, 3000, 3500 };

// The props: for each, the map, then (flying) the camera a few metres from it, saved after 8 frames.
struct look {
	int level;
	int32_t eye[3];
	int yaw;
};
const look prop_looks[] = {
	{ 0, { 2542, 104, 272 }, 768 }, { 0, { 2672, 104, 402 }, 0 }, // sword
	{ 0, { 2802, 104, 272 }, 256 }, { 0, { 2672, 104, 142 }, 512 },
	{ 0, { -882, 40, 2208 }, 768 }, { 0, { -752, 40, 2338 }, 0 }, // talltorch
	{ 0, { -622, 40, 2208 }, 256 }, { 0, { -752, 40, 2078 }, 512 },
	{ 0, { -868, -66, -3424 }, 768 }, { 0, { -608, -66, -3164 }, 0 }, // lifeboat
	{ 0, { -348, -66, -3424 }, 256 }, { 0, { -608, -66, -3684 }, 512 },
	{ 0, { -642, -6, -3264 }, 768 }, { 0, { -512, -6, -3134 }, 0 }, // oar
	{ 0, { -382, -6, -3264 }, 256 }, { 0, { -512, -6, -3394 }, 512 },
	{ 0, { -18, 88, -2800 }, 768 }, { 0, { 112, 88, -2670 }, 0 }, // candle
	{ 0, { 242, 88, -2800 }, 256 }, { 0, { 112, 88, -2930 }, 512 },
	{ 0, { 2030, 72, 64 }, 768 }, { 0, { 2160, 72, 194 }, 0 }, // book
	{ 0, { 2290, 72, 64 }, 256 }, { 0, { 2160, 72, -66 }, 512 },
	{ 0, { -930, 88, 3056 }, 768 }, { 0, { -800, 88, 3186 }, 0 }, // torch
	{ 0, { -670, 88, 3056 }, 256 }, { 0, { -800, 88, 2926 }, 512 },
	{ 1, { -1154, 104, 512 }, 768 }, { 1, { -1024, 104, 642 }, 0 }, // torch
	{ 1, { -894, 104, 512 }, 256 }, { 1, { -1024, 104, 382 }, 512 },
	{ 1, { -802, -24, 48 }, 768 }, { 1, { -672, -24, 178 }, 0 }, // talltorch
	{ 1, { -542, -24, 48 }, 256 }, { 1, { -672, -24, -82 }, 512 },
	{ 1, { -738, -8, 48 }, 768 }, { 1, { -608, -8, 178 }, 0 }, // crossbow
	{ 1, { -478, -8, 48 }, 256 }, { 1, { -608, -8, -82 }, 512 },
};
constexpr int look_frames = 8;

// The fight, walking: onto the oar by the lifeboat, then east of the darkling at x 1920, z -1024
// that goes for the player, facing it.
const put fight_puts[] = {
	{ 20, { -512, 120, -3264 }, 256 }, // on the oar
	{ 60, { 1760, 200, -1024 }, 768 }, // four metres east of the darkling, facing it
	{ 75, { 1767, 140, -960 }, 0 }, // back a step, facing south: where it landed
};
const int fight_saves[] = { 30, 61, 63, 65, 67, 70, 78, 84, 90, 100, 110, 125, 140, 160, 200, 205, 225, 300 };

// The end, walking, in the cathedral: the crossbow, the golem, and the portal it leaves.
const put end_puts[] = {
	{ 5, { -608, 40, 48 }, 256 }, // on the crossbow
	{ 20, { -1424, 530, 480 }, 512 }, // 14 m south of the golem, facing it
	{ 60, { -1424, 530, 680 }, 512 }, // 9 m: it roars
	{ 420, { -1040, 530, 960 }, 512 }, // into the portal it left
};

} // namespace places
