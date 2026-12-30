// Wanderyn's player, for the engine's walk (../engine/walk_player.h includes this from whichever game
// it is built with): how fast it goes, in pmove's terms.
#pragma once
#include <pmove.h>

#include "player_speeds_gen.h"

// scripts/player_speeds.gd, in map units, 40 to the metre. The rest are pmove's defaults, which are GoldSrc's.
struct map_units {
	using real = double;
	static constexpr real lit(double metres) { return metres * 40; }
};
inline constexpr pmove::config player_config() {
	using speeds = player_speeds::PlayerSpeeds<map_units>;
	pmove::config k;
	k.max_speed = pmove::lit(speeds::SPRINT);
	k.walk_speed = pmove::lit(speeds::WALK);
	k.gravity = pmove::lit(speeds::GRAVITY);
	k.jump_speed = pmove::lit(speeds::JUMP);
	return k;
}
