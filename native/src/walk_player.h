// The walking player's world, for the walk (walk.cpp) of every native build: the game on the GBA,
// the calculator and its simulator, and the walk's check on the PC (pc/walk_hash.cpp).
// pmove-godot's player move (pmove.h) in fixed16, its traces through a hop::lite world
// (pmove_lite.h) whose traceable is the level (lite_world.h): the map's BSP hulls and, on the
// island, its ground.
//
// Nothing here is a global: each build keeps the level and the lite world where it wants them (the
// GBA in EWRAM), built in place, since as globals with constructors they would need static
// initialisation and atexit, which neither the cart nor the calculator has.
#pragma once
#include <stdint.h>

#include <new>

#include "hull_blob.h"
#include "lite_world.h"
#include "map.h"
#include "walk_script.h"

#include <pmove.h>
#include <pmove_lite.h>

namespace walk_player {

using F = pmove::F;
using lite_t = hop::lite::world<F, 1, 1, true>;
using player_world = pmove_lite::world<lite_t, lite_world::level>;

inline constexpr pmove::config config = walk_script::player_config();

// The level hop traces against, built in mem (sizeof(lite_world::level), aligned for it): the
// map's hulls (hull_blob.h's, loaded) and its ground, or none.
inline lite_world::level * make_level(
    void * mem, const uint8_t * map, const map::ground * ground, hopbsp::hull<F> * hulls) {
	F mins[3], maxs[3];
	lite_world::bound_of(map, ground, mins, maxs);
	return new (mem) lite_world::level(hulls, ground, mins, maxs);
}

// pmove's world, fresh: the level and the player's body where p is. Its lite world is built in
// lite_mem (sizeof(lite_t), aligned for it).
inline player_world world_for(void * lite_mem, lite_world::level * level, const pmove::player & p) {
	lite_t * lite = new (lite_mem) lite_t();
	lite->set_traceable(level);
	player_world w;
	w.lite = lite;
	w.level = level;
	w.add(p);
	return w;
}

// One tick of the player, and its body after it.
inline void tick(pmove::player & p, const pmove::command & c, player_world & world) {
	pmove::tick(p, c, world, config);
	world.place(p);
}

// The eye between two ticks: a (Q16) of the way from p to q, in Q16 map units.
inline void eye_between(const pmove::player & p, const pmove::player & q, int32_t a, int32_t eye[3]) {
	for (int i = 0; i < 3; ++i) {
		const int32_t d = q.origin[i].raw - p.origin[i].raw;
		eye[i] = p.origin[i].raw + static_cast<int32_t>((static_cast<int64_t>(d) * a) >> 16);
	}
	eye[2] += pmove::eye_above_origin << 16;
}

// The player's ticks due in a frame: ticks every period, at most max_ticks in one frame (past that
// the game slows rather than the frame). acc is the time not yet ticked; each() runs one tick.
// Returns how many ran.
template <class Each>
int run_due(uint32_t & acc, uint32_t period, int max_ticks, Each each) {
	int ran = 0;
	while (acc >= period) {
		if (ran == max_ticks) {
			acc %= period;
			break;
		}
		each();
		acc -= period;
		++ran;
	}
	return ran;
}

// How far (Q16) the time not yet ticked is into the next tick.
inline int32_t fraction_of(uint32_t acc, uint32_t period) {
	return static_cast<int32_t>((static_cast<uint64_t>(acc) << 16) / period);
}

} // namespace walk_player
