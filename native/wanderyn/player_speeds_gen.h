// Made by lite-godot's tools/gdsub.py from scripts/player_speeds.gd, which is its own host: edit
// that, not this. gdsub.py --check says whether it is up to date.
//
// How the player moves, for every build: Godot's player.gd reads this, and the GBA and the calculator the C++
// gdsub makes of it (native/wanderyn/player_speeds_gen.h). Metres and seconds.
#pragma once
#include <stdint.h>

namespace player_speeds {

template <typename Host> struct PlayerSpeeds : Host {
	using real = typename Host::real;
	using Host::Host;

	static constexpr real WALK = Host::lit(5.0);
	static constexpr real SPRINT = Host::lit(10.0);
	static constexpr real JUMP = Host::lit(6.0);
	static constexpr real GRAVITY = Host::lit(14.7); // half as much again as the world's 9.8
};

} // namespace player_speeds
