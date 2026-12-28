// What a game throws or fires: straight, with no gravity, until it meets the level or a body, or its
// life is over; then its burst shows a while. A game's own shot adds what it needs to shot (its
// harm, whose it is).
#pragma once
#include <stdint.h>
#include <string.h>

#include "mover.h"

namespace shots {

struct shot {
	int32_t pos[3] {}; // Q16 map units: its tip
	int32_t was[3] {}; // pos at the tick before, to draw it between
	int32_t vel[3] {}; // Q16 map units a second
	uint32_t age_ms = 0; // flying, or since it burst
	bool flying = false, burst = false;
};

// A free one of a game's shots, flying: one not in flight nor showing its burst, else the oldest.
template <class Shot, int n>
Shot & free_of(Shot (&all)[n]) {
	Shot * b = &all[0];
	for (Shot & c : all)
		if (!c.flying && !c.burst) {
			b = &c;
			break;
		} else if (c.age_ms > b->age_ms) {
			b = &c;
		}
	*b = Shot {};
	b->flying = true;
	return *b;
}

// A tick of a shot: on, stopped by the first thing it meets in through's traces (null for none),
// or by meet(from, to), which may stop it at something of the game's own, moving to and saying so.
// It flies life_ms at most, and its burst shows burst_ms. True in the tick it bursts: at its pos.
template <class Meet>
bool step(shot & s, uint32_t dt_ms, uint32_t life_ms, uint32_t burst_ms, walk_player::player_world * through, Meet meet) {
	s.age_ms += dt_ms;
	if (s.burst && s.age_ms >= burst_ms)
		s.burst = false;
	if (!s.flying)
		return false;
	int32_t to[3];
	for (int i = 0; i < 3; i++)
		to[i] = s.pos[i] + static_cast<int32_t>(int64_t(s.vel[i]) * dt_ms / 1000);
	bool met = through && mover::probe(*through, s.pos, to);
	if (meet(s.pos, to))
		met = true;
	memcpy(s.pos, to, sizeof to);
	if (met) {
		s.flying = false;
		s.burst = true;
		s.age_ms = 0;
	} else if (s.age_ms >= life_ms) {
		s.flying = false;
	}
	return met;
}

} // namespace shots
