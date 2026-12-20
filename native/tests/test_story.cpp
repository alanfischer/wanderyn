// The story (native/src/story.h) played through on the PC: the whole of it in Godot's space,
// the cellar's way in on the calculator's, and a soldier missing. ./run.sh builds and runs it.
#include <assert.h>
#include <stdio.h>

#include "story.h"

using namespace story;

namespace {

template <typename T> struct play {
	machine<T> tale;
	facts<T> f;
	command said[8];
	int n = 0;

	explicit play(const space<T> & s) : tale(s, first_step) {}

	void put(T (&p)[3], T x, T y, T z) {
		p[0] = x;
		p[1] = y;
		p[2] = z;
	}
	void think() { n = tale.think(f, said, 8); }
	bool says(act what, uint8_t who = nobody, int arg = -1) const {
		for (int i = 0; i < n; ++i)
			if (said[i].what == what && (who == nobody || said[i].who == who) && (arg < 0 || said[i].arg == arg))
				return true;
		return false;
	}
	// Godot's space: metres, y up; a point on the ground at x, z.
	void ground(T (&p)[3], T x, T z) { put(p, x, T {}, z); }
};

void whole_story() {
	play<float> g(godot_space);
	auto & f = g.f;
	f.present[player] = f.present[bob] = f.present[jeff] = f.present[fred] = true;
	g.ground(f.pos[player], 0, 0);
	g.ground(f.pos[bob], 10, 0);
	g.ground(f.pos[jeff], 30, 0);
	g.ground(f.pos[fred], 31, 0);
	const float spots[points][2] = { { 12, 0 }, { 14, 0 }, { 20, 0 }, { 40, 0 }, { 42, 0 }, { 44, 0 }, { 46, 0 },
		                             { 40, 1 }, { 42, 1 }, { 44, 1 }, { 60, 0 }, { 80, 0 } };
	for (int p = 0; p < points; ++p) {
		g.ground(f.at[p], spots[p][0], spots[p][1]);
		f.has[p] = true;
	}
	f.has[portal] = false;

	g.think(); // Bob is 10 m off: nothing
	assert(g.n == 0 && g.tale.get_step() == bob_wait_for_player_1);
	g.ground(f.pos[player], 7, 0); // 3 m: Bob speaks, then walks
	g.think();
	assert(g.says(act::say, bob, 1) && g.tale.get_step() == bob_talk_to_player_1);
	f.speaking[bob] = true;
	g.think();
	assert(g.n == 0);
	f.speaking[bob] = false;
	g.think();
	assert(g.says(act::walk, bob, bob_1));
	g.ground(f.pos[bob], 12.5f, 0.5f); // 0.7 m off the point, on the ground: there
	f.pos[bob][1] = 5; // height doesn't count
	g.think();
	assert(g.says(act::say, bob, 2));
	g.think();
	assert(g.says(act::walk, bob, bob_2));
	g.ground(f.pos[bob], 14, 0);
	g.think();
	assert(g.says(act::walk, bob, bob_3));
	g.think();
	assert(g.tale.get_step() == jeff_wait_for_player_1);

	g.ground(f.pos[player], 28, 0); // near Jeff: Fred turns to him, he speaks
	g.think();
	assert(g.says(act::face, fred) && g.said[0].target == jeff && g.says(act::say, jeff, 1));
	const step talk[] = { fred_talk_to_player_1, jeff_talk_to_player_2, fred_talk_to_player_2, jeff_talk_to_player_3,
		                  fred_talk_to_player_3, jeff_talk_to_player_4 };
	for (step s : talk) { // they take turns
		g.think();
		assert(g.tale.get_step() == s && g.n == 2);
	}
	g.think();
	assert(g.says(act::walk, jeff, jeff_1) && g.says(act::walk, fred, fred_1));
	g.ground(f.pos[jeff], 40, 0);
	g.think();
	assert(g.n == 0); // Fred still on his way
	g.ground(f.pos[fred], 40, 1);
	g.think();
	assert(g.says(act::say, jeff, 5) && g.says(act::face, fred));
	g.think();
	assert(g.tale.get_step() == jeff_wait_for_weapon);
	g.ground(f.pos[player], 37, 0); // 3 m: not near enough
	g.think();
	assert(g.n == 0);
	g.ground(f.pos[player], 39, 0);
	g.think();
	assert(g.says(act::walk, jeff, jeff_2) && g.says(act::walk, fred, fred_2));
	g.ground(f.pos[jeff], 42, 0);
	g.ground(f.pos[fred], 42, 1);
	g.think();
	assert(g.says(act::walk, jeff, jeff_3));
	g.ground(f.pos[jeff], 44, 0);
	g.ground(f.pos[fred], 44, 1);
	g.think();
	assert(g.says(act::walk, jeff, jeff_4) && !g.says(act::walk, fred));
	g.ground(f.pos[jeff], 46, 0);
	g.think();
	assert(g.tale.get_step() == wait_for_cellar);

	g.ground(f.pos[player], 60, 1.5f);
	f.pos[player][1] = 1; // the cellar counts height: 1.8 m away
	g.think();
	assert(g.says(act::play, nobody, music_cathedral) && g.says(act::load_level_2) && g.tale.get_step() == level_2);

	g.think(); // the golem
	assert(g.n == 0);
	f.golem = f.golem_roaring = true;
	g.think();
	assert(g.says(act::play, nobody, music_stop));
	f.golem_roaring = false;
	g.think();
	assert(g.says(act::play, nobody, music_battle));
	f.golem_dead = true;
	g.think();
	assert(g.says(act::show_portal) && g.tale.get_step() == golem_dead);
	f.has[portal] = true;
	g.ground(f.pos[player], 77, 0);
	g.think();
	assert(g.says(act::credits) && g.tale.get_step() == credits_screen_1);
	g.think();
	assert(g.n == 0); // the screens are the game's
}

void cellar_early() {
	play<float> g(godot_space);
	g.f.present[player] = g.f.present[bob] = true;
	g.f.has[load_level_2] = true;
	g.ground(g.f.at[load_level_2], 5, 5);
	g.ground(g.f.pos[player], 5, 6);
	g.think(); // a player who finds the cellar before Bob goes in
	assert(g.says(act::load_level_2));
}

void calculator() {
	// The calculator: no soldiers, Q16 map units, z up; the cellar 2 m (80 units) off.
	play<int32_t> c(map_space);
	c.f.present[player] = true;
	c.f.has[load_level_2] = true;
	c.put(c.f.at[load_level_2], 992 << 16, 3144 << 16, -176 * 65536);
	c.put(c.f.pos[player], 992 << 16, (3144 + 81) << 16, -176 * 65536);
	c.think();
	assert(c.n == 0 && c.tale.get_step() == bob_wait_for_player_1);
	c.f.pos[player][1] = (3144 + 79) << 16;
	c.think();
	assert(c.says(act::load_level_2));
	assert(point_of("LoadLevel2", 0) == load_level_2 && point_of("Jeff", 4) == jeff_4 && point_of("Jeff", 5) == no_point);
}

void soldier_missing() {
	play<float> g(godot_space);
	g.tale.set_step(jeff_fred_walk_to_point_1);
	g.f.present[player] = g.f.present[jeff] = true; // Fred is gone: Jeff needn't wait for him
	g.f.has[jeff_1] = true;
	g.think();
	assert(g.says(act::say, jeff, 5) && !g.says(act::face, fred));
}

} // namespace

int main() {
	whole_story();
	cellar_early();
	calculator();
	soldier_missing();
	printf("test_story: ok\n");
	return 0;
}
