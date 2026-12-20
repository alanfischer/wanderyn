// Walking: the GBA walk's player on the calculator, through the same code (native/src/walk_player.h,
// which gba/src/walk_main.cpp uses too). pmove-godot's player move (pmove.h) in fixed16, its traces
// through hop::lite (or full hop, with PHYSICS=hop) against the level: the map's BSP hulls (native/src/hull_blob.h,
// the --big-endian blob on the calculator) and, on the island, its ground (native/src/lite_world.h).
// Gravity, stairs, slopes, water and jumping are pmove's; the numbers are Wanderyn's player
// (native/src/walk_script.h). Platform free.
#pragma once
#include <stdint.h>

#include "render.h"
#include "walk_player.h"

namespace walk {

// The player ticks 20 times a second, as on the GBA; the camera is drawn between the last two.
inline constexpr uint32_t tick_us = 50000;

// map: the renderer's blob; hulls: convert_hulls.py's, in the CPU's byte order. The player stands
// at the map's start. Called again with another map, it starts over there. False if the hull blob
// is rejected.
bool init(const uint8_t * map, const uint8_t * hulls);

// The player standing where the eye is (Q16 map units), still. False, and the player left where
// it was, if its box doesn't fit there: in a wall, or outside the map.
bool place_eye(const int32_t eye[3]);

// The map's player start, as an eye and a facing (1024 to a turn).
void start_pose(int32_t eye[3], int & yaw);

// One tick: forward and side are -1, 0 or 1, yaw 1024 to a turn.
void tick(int yaw, int forward, int side, bool jump, bool sprint);

// The eye between the last two ticks, a (Q16) of the way from the one before to the last.
void eye_between(int32_t a, int32_t eye[3]);

// The player's origin, the centre of its box (Q16 map units).
void origin(int32_t o[3]);

// The player's world: the simulator, the level, and the player's body (self). Others share it
// (cast.h's soldiers and darklings add their own bodies), through a copy, each with its own self.
// It is made anew whenever the player is placed (place_eye, init): generation counts the times, so
// that whoever added bodies knows to add them again.
walk_player::player_world * world();
uint32_t generation();
// The player's body out of everyone's way, while flying: placed again by the next tick.
void park();

// The GBA walk's check (walk_main.cpp's run_ticks): its scripted player from the map's start for
// n ticks, and a hash of the player after each. The GBA, the PC and the calculator give the same
// hash for the same map: 1200 ticks of the cathedral match `make walk-bench`'s WALK_HASH.
uint64_t script_hash(int n);

} // namespace walk
