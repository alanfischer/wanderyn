// What lite-godot's gba/platform_gba.cpp needs of Wanderyn: its maps (gba/src/gamedata.S), its frame, and
// the key help.
#pragma once
#include "game.h"

// The island (its ground with the margin of sea the ARM ground loop needs) and the cathedral, and
// their hulls, little-endian.
extern "C" const uint8_t island_blob[], island_hulls[], cathedral_blob[], cathedral_hulls[];

namespace game_gba {

inline bool start() { return game::init({ island_blob, island_hulls }, { cathedral_blob, cathedral_hulls }); }
inline bool frame() { return game::frame(); }

inline const char * const walking_help[] = { "PAD MOVE  SELECT UP DOWN LOOK", "L R STRAFE  A JUMP  B SWING",
	                                         "START FLY  SELECT L R VIEW", nullptr };
inline const char * const flying_help[] = { "PAD MOVE  SELECT UP DOWN LOOK", "L R STRAFE  A UP  B DOWN",
	                                        "START WALK  SELECT L R VIEW", nullptr };

} // namespace game_gba
