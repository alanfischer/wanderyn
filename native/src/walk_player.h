// The walking player's world, one copy for every build that walks: the GBA walk ROM and its PC
// check (gba/src/walk_main.cpp) and the calculator (cg50/src/walk.cpp). pmove-godot's player move
// (pmove.h) in fixed16, its traces through a simulator whose level is lite_world.h's: the map's BSP
// hulls and, on the island, its ground.
//
// The simulator is hop::lite (pmove_lite.h), or with WALK_HOP defined full hop (pmove_hop.h):
// PHYSICS=hop, for the add-in, the calculator's PC sim and the GBA walk's PC check. Both worlds
// have the same members and take the same level, so nothing past the lines below knows which it
// has. Full hop needs the heap and libstdc++; lite needs neither, and is what the cart and the
// add-in ship with.
//
// Nothing here is a global: each build keeps the level and the simulator where it wants them (the
// GBA in EWRAM), built in place, since as globals with constructors they would need static
// initialisation and atexit, which neither the cart nor the calculator has.
#pragma once
#include <stdint.h>

#include <new>
#include <type_traits>

#include "hull_blob.h"
#include "lite_world.h"
#include "map.h"
#include "walk_script.h"

#include <pmove.h>
#ifdef WALK_HOP
#include <pmove_hop.h>
#else
#include <pmove_lite.h>
#endif

// How many bodies the simulator holds: the player's alone, or (the calculator, whose soldiers and
// darklings are bodies too, cast.h's) more.
#ifndef WALK_BODIES
#define WALK_BODIES 1
#endif

namespace walk_player {

using F = pmove::F;
#ifdef WALK_HOP
using player_world = pmove_hop::world<lite_world::level>;
#else
using player_world = pmove_lite::world<hop::lite::world<F, WALK_BODIES, 1, true>, lite_world::level>;
#endif
using sim_t = player_world::simulator;

// Room for the simulator, kept where the build wants it. fresh() builds a new one there, taking
// the last one down first when it has something to free: full hop's holds the heap, lite's doesn't.
template <typename S> struct slot {
	alignas(S) uint8_t mem[sizeof(S)];
	S * live = nullptr;
	S * fresh() {
		if constexpr (!std::is_trivially_destructible_v<S>)
			if (live)
				live->~S();
		return live = new (mem) S();
	}
};
using sim_slot = slot<sim_t>;

inline constexpr pmove::config config = walk_script::player_config();

// The level hop traces against, built in mem (sizeof(lite_world::level), aligned for it): the
// map's hulls (hull_blob.h's, loaded) and its ground, or none.
inline lite_world::level * make_level(
    void * mem, const uint8_t * map, const map::ground * ground, hopbsp::hull<F> * hulls) {
	F mins[3], maxs[3];
	lite_world::bound_of(map, ground, mins, maxs);
	return new (mem) lite_world::level(hulls, ground, mins, maxs);
}

// pmove's world, fresh: a new simulator in sim, the level in it, and the player's body where p is.
inline player_world world_for(sim_slot & sim, lite_world::level * level, const pmove::player & p) {
	player_world w;
	w.attach(sim.fresh(), level);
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
