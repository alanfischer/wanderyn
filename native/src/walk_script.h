// The walk's scripted player, shared by the walk ROM (gba/src/walk_main.cpp), the lite bench
// (gba/src/lite_bench.cpp) and the calculator: where it starts, and a wanderer that walks and
// sprints from there, turns when something stops it, strafes and jumps now and then. The script
// reads only the player's own state, so the same ticks come out however the frames fall.
//
// Integer arithmetic throughout, so the GBA and the PC take the same steps bit for bit.
#pragma once
#include <stdint.h>
#include <string.h>

#include "ground_trace.h"
#include "hull_blob.h"
#include "map.h"
#include "tables.h"

#include <pmove.h>

namespace walk_script {

using F = pmove::F;

// Wanderyn's player (scripts/player.gd) in map units, 40 to the metre: walk 5 m/s, sprint 10,
// jump 6, gravity 9.8 x 1.5. The rest are pmove's defaults, which are GoldSrc's.
inline constexpr pmove::config player_config() {
	pmove::config k;
	k.max_speed = pmove::lit(400); // sprinting
	k.walk_speed = pmove::lit(200);
	k.gravity = pmove::lit(588);
	k.jump_speed = pmove::lit(240);
	return k;
}

// Where the walk starts: the renderer blob's camera 0, the player start, at eye height. On the
// island, camera 1: the start is on a steep shore at the south tip, which leads the walk into the
// sea, while the converter puts the other cameras on its land, away from the shore.
struct start_pose {
	int32_t eye[3]; // Q16
	int yaw;
};

inline start_pose camera_pose(const uint8_t * blob, int k) {
	map::header h;
	map::camera c;
	memcpy(&h, blob, sizeof h);
	memcpy(&c, blob + h.sec[map::sec_cameras].offset + k * sizeof c, sizeof c);
	return start_pose { { c.pos[0], c.pos[1], c.pos[2] }, c.yaw };
}

inline start_pose start_of(const uint8_t * blob) {
	map::header h;
	memcpy(&h, blob, sizeof h);
	return camera_pose(blob, h.sec[map::sec_ground].count ? 1 : 0);
}

// Facing and turning, 1024 to a turn as the renderer has it: forward is (cos, sin, 0).
inline F cos_of(int yaw) { return F::from_raw(sin_q14[(yaw & 1023) + 256] * 4); }
inline F sin_of(int yaw) { return F::from_raw(sin_q14[yaw & 1023] * 4); }

// The input: move forward, back, or strafe in the facing, normalised on the diagonals.
inline pmove::command make_command(int yaw, int forward, int side, bool jump, bool sprint) {
	pmove::command c;
	const F fx = cos_of(yaw), fy = sin_of(yaw); // forward
	const F rx = fy, ry = -fx; // right
	F x = fx * forward + rx * side, y = fy * forward + ry * side;
	if (forward && side) {
		const F half_root2 = pmove::lit(0.70710678);
		x = x * half_root2;
		y = y * half_root2;
	}
	c.wish[0] = x;
	c.wish[1] = y;
	c.jump = jump;
	c.sprint = sprint;
	return c;
}

// The scripted player. All integer state, seeded, and fed only the player's own state.
struct wanderer {
	uint32_t seed = 0x2545F491u;
	int yaw = 0, target = 0;
	int hold = 0; // ticks left of the current mood
	bool sprint = true;
	int side = 0;
	F last[2] = {};
	int moving_for = 0;
	const map::ground * ground = nullptr; // on the island: the sea is all round it, so the shore turns it back

	// The sea 64 units ahead, where the ground dips below the water's level.
	bool sea_ahead(const pmove::player & p) const {
		const F x = p.origin[0] + cos_of(yaw) * 64, y = p.origin[1] + sin_of(yaw) * 64;
		return ground_trace::height(ground_trace::field_of(*ground, 0), x.raw, y.raw) < ground->base;
	}

	uint32_t next() {
		seed = seed * 1664525u + 1013904223u;
		return seed >> 16;
	}

	pmove::command step(const pmove::player & p) {
		const bool keep_dry = ground != nullptr;
		const F dx = p.origin[0] - last[0], dy = p.origin[1] - last[1];
		last[0] = p.origin[0];
		last[1] = p.origin[1];
		// Stopped by something, once up to speed, walking or swimming (or, on the island, wedged
		// in a gully too steep to stand in): turn away from it, a quarter turn or more.
		const bool stalled =
		    (p.on_ground || p.in_water || keep_dry) && moving_for > 10 && dx * dx + dy * dy < pmove::lit(4);
		if (stalled && yaw == target) {
			target = (yaw + 256 + static_cast<int>(next() % 512)) & 1023;
			moving_for = 0;
		} else if (keep_dry && yaw == target && (p.in_water || sea_ahead(p))) { // back the way it came
			target = (yaw + 384 + static_cast<int>(next() % 256)) & 1023;
			moving_for = 0;
		}
		if (--hold <= 0) { // a new mood: drift the heading, walk or run, maybe strafe
			hold = 20 + static_cast<int>(next() % 60);
			target = (target + static_cast<int>(next() % 257) - 128) & 1023;
			sprint = next() % 4 != 0;
			side = next() % 5 == 0 ? (next() % 2 ? 1 : -1) : 0;
		}
		int d = ((target - yaw + 512) & 1023) - 512; // turn toward the target, 32 a tick
		if (d > 32)
			d = 32;
		if (d < -32)
			d = -32;
		yaw = (yaw + d) & 1023;
		++moving_for;
		const bool jump = p.on_ground && next() % 50 == 0;
		return make_command(yaw, 1, side, jump, sprint);
	}
};

struct walk_state {
	pmove::player player;
	wanderer bot;
};

// A player standing still with its eye at eye (Q16 map units).
inline pmove::player player_at(const int32_t eye[3]) {
	pmove::player p;
	for (int i = 0; i < 3; ++i)
		p.origin[i] = F::from_raw(eye[i]);
	p.origin[2] = p.origin[2] - F::from_int(pmove::eye_above_origin);
	return p;
}

// ground: the island's, or null.
inline walk_state start_at(const start_pose & s, const map::ground * ground) {
	walk_state w;
	w.player = player_at(s.eye);
	w.bot.yaw = w.bot.target = s.yaw & 1023;
	w.bot.ground = ground;
	w.bot.last[0] = w.player.origin[0];
	w.bot.last[1] = w.player.origin[1];
	return w;
}

inline uint64_t hash_player(uint64_t h, const pmove::player & p) {
	auto mix = [&](int32_t v) { hulls::mix(h, v); };
	for (int i = 0; i < 3; ++i) {
		mix(p.origin[i].raw);
		mix(p.velocity[i].raw);
	}
	mix(p.on_ground);
	mix(p.in_water);
	mix(p.waterjump_ticks);
	return h;
}

} // namespace walk_script
