// Wanderyn's player, for the engine's walk (../engine/walk_player.h includes this from whichever game
// it is built with): how fast it goes, in pmove's terms.
#pragma once
#include <pmove.h>

// scripts/player.gd in map units, 40 to the metre: walk 5 m/s, sprint 10, jump 6, gravity 9.8 x 1.5.
// The rest are pmove's defaults, which are GoldSrc's.
inline constexpr pmove::config player_config() {
	pmove::config k;
	k.max_speed = pmove::lit(400); // sprinting
	k.walk_speed = pmove::lit(200);
	k.gravity = pmove::lit(588);
	k.jump_speed = pmove::lit(240);
	return k;
}
