// A creature's body in the player's world (walk_player.h's simulator): moved by pmove toward the
// velocity its game asks for, as a PmoveCharacter3D is in Godot, so that it meets the map, the
// other bodies and the player, and the player meets it. Where it stands is its feet's place, Q16 map
// units; its velocity Q16 map units a second.
#pragma once
#include <stdint.h>

#include "angle.h"
#include "space.h"
#include "walk_player.h"

namespace mover {

// pmove's player, its box hull 1's (as the player's), and the world as it sees it: the shared
// simulator, itself left out of its traces.
struct body {
	walk_player::player_world world {};
	pmove::player mover {};
	bool in = false; // in the simulator: added since it was last made
	// Its last tick left it where it was, still on dry ground, wanting to go nowhere: pmove's next
	// would too, while nothing comes near (move).
	bool settled = false;
};
// The box's centre is this far over the feet (pmove's feet_below_origin, hull 1's).
constexpr int32_t body_feet = pmove::feet_below_origin << 16;

inline void place(body & b, const int32_t feet[3]) {
	for (int i = 0; i < 3; i++)
		b.mover.origin[i] = pmove::F::from_raw(feet[i] + (i == 2 ? body_feet : 0));
}
// Into world, standing at feet: again each time the world is made anew (walk::generation).
inline void add(body & b, const walk_player::player_world & world, const int32_t feet[3]) {
	b.world = world;
	b.mover = pmove::player {};
	place(b, feet);
	b.world.add(b.mover);
	b.in = true;
	b.settled = false;
}
// Out of everyone's way, far under the map: unseen, or gone.
inline void park(body & b) {
	if (!b.in)
		return;
	pmove::player away = b.mover;
	away.origin[2] = pmove::F::from_int(-30000);
	for (pmove::F & v : away.velocity)
		v = pmove::F {};
	b.world.place(away);
	b.settled = false;
}

// Whether p is within 2 m of feet across and 3 m up or down: near enough for a settled body to
// stand on or against it.
inline bool near(const int32_t p[3], const int32_t feet[3]) {
	// In 32 bits: a map is under 2^15 units across.
	auto within = [&](int i, int32_t r) {
		return static_cast<uint32_t>(p[i]) - static_cast<uint32_t>(feet[i]) + static_cast<uint32_t>(r - 1) < static_cast<uint32_t>(2 * r - 1);
	};
	return within(0, 2 * space::metre) && within(1, 2 * space::metre) && within(2, 3 * space::metre);
}

// A tick of a body: pmove's ticks, 50 ms at most each, from feet with vel, wishing across
// the ground at vel's own speed and way (creature.gd's _steer_toward_velocity), under gravity
// if it falls; then feet and vel where pmove left them. floor: it stands on something; wall: what
// was in its way took half its speed or more; either may be null. It can't push the player, and
// the player can't push it.
//
// crowded(): whether another body is near() it, asked only of a settled one: what it stands on or
// against might move, so it ticks again.
template <class Crowded>
void move(body & b, int32_t feet[3], int32_t vel[3], uint32_t dt_ms, bool falls, bool * floor, bool * wall, Crowded crowded) {
	using pmove::F;
	if (!b.in)
		return;
	const bool still = !vel[0] && !vel[1] && !vel[2];
	if (still && b.settled && b.mover.origin[0].raw == feet[0] && b.mover.origin[1].raw == feet[1] &&
	    b.mover.origin[2].raw == feet[2] + body_feet && !crowded()) {
		if (floor) // where its last tick left it, as that tick did
			*floor = true;
		if (wall)
			*wall = false;
		return;
	}
	const int32_t was[3] = { feet[0], feet[1], feet[2] };
	place(b, feet);
	for (int i = 0; i < 3; i++)
		b.mover.velocity[i] = F::from_raw(vel[i]);
	const int64_t across = space::length(vel[0], vel[1]);
	pmove::command c;
	c.sprint = true;
	if (across > (1 << 16)) { // over a unit a second
		c.wish[0] = F::from_raw(ratio16(vel[0], across));
		c.wish[1] = F::from_raw(ratio16(vel[1], across));
	}
	pmove::config k = walk_player::config;
	k.max_speed = F::from_raw(static_cast<int32_t>(across));
	if (!falls)
		k.gravity = F {};
	// Up off the ground (a darkling's leap) is a jump: pmove keeps on the ground what rises
	// slower than 180 units a second, as GoldSrc does, where Godot's floor lets it go.
	if (vel[2] > space::metre && b.mover.on_ground) {
		c.jump = true;
		k.jump_speed = F::from_raw(vel[2]);
		b.mover.jump_held = false;
	}
	while (dt_ms) {
		const uint32_t ms = dt_ms > 50 ? 50 : dt_ms;
		dt_ms -= ms;
		k.dt = F::from_raw(static_cast<int32_t>((int64_t(ms) << 16) / 1000));
		pmove::tick(b.mover, c, b.world, k);
		b.world.place(b.mover);
		c.jump = false;
	}
	for (int i = 0; i < 3; i++) {
		vel[i] = b.mover.velocity[i].raw;
		feet[i] = b.mover.origin[i].raw - (i == 2 ? body_feet : 0);
	}
	b.settled = still && b.mover.on_ground && !b.mover.in_water && !b.mover.waterjump_ticks && !vel[0] && !vel[1] &&
	            !vel[2] && feet[0] == was[0] && feet[1] == was[1] && feet[2] == was[2];
	if (floor)
		*floor = b.mover.on_ground;
	if (wall)
		*wall = across > space::metre / 10 && 2 * space::length(vel[0], vel[1]) < across;
}

// Whether the line from a to b meets nothing of the level, the map or the ground: a ray at the
// world's geometry only, the bodies left out.
inline bool clear_line(walk_player::player_world & world, const int32_t a[3], const int32_t b[3]) {
	using pmove::F;
	F fa[3], fb[3];
	for (int i = 0; i < 3; i++) {
		fa[i] = F::from_raw(a[i]);
		fb[i] = F::from_raw(b[i]);
	}
	return world.level->clear(fa, fb);
}
// The line from a toward b, stopped by the first thing it meets, the level or a body (world's own
// left out): whether it met one, and where it got to into b.
inline bool probe(walk_player::player_world & world, const int32_t a[3], int32_t b[3]) {
	using pmove::F;
	F fa[3], fb[3];
	for (int i = 0; i < 3; i++) {
		fa[i] = F::from_raw(a[i]);
		fb[i] = F::from_raw(b[i]);
	}
	const pmove::trace_result tr = world.probe(fa, fb);
	if (tr.hit)
		for (int i = 0; i < 3; i++)
			b[i] = tr.endpos[i].raw;
	return tr.hit;
}

} // namespace mover
