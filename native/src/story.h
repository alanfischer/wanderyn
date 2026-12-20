// Wanderyn's goals and objectives: the story's steps, from Bob waiting for the player on the
// island to the portal after the golem, and what moves it from one step to the next. One copy
// for every build: the Godot game calls it through the wanderyn extension (native/godot,
// scripts/story_manager.gd), and the calculator demo (cg50/src/demo.cpp) runs it for its way
// into the cathedral.
//
// The story only decides. Each think, the game reports what it sees (facts: where the player,
// the soldiers and the story points are, who is speaking, the golem), and think() moves the
// step on and says what should happen (commands: who speaks which line, who walks where, which
// music plays). The game carries the commands out with its own voices, scenes and music; a
// build without soldiers (the calculator) reports none and the story waits for them, but the
// way into the cathedral works there as in the game.
//
// Plain C++17 for every target, the GBA and the calculator included: no heap, no exceptions,
// no library beyond <stdint.h> and <type_traits>. Templated on the game's scalar: Godot's float
// in metres, y up; the native builds' Q16 map units (40 to the metre), z up.
#pragma once
#include <stdint.h>
#include <string.h>

#include <type_traits>

namespace story {

// The steps, in the order of scripts/story_manager.gd's State, which shares the numbers.
enum step : uint8_t {
	none,
	title_screen,
	controls_screen,
	bob_wait_for_player_1,
	bob_talk_to_player_1,
	bob_walk_to_point_1,
	bob_talk_to_player_2,
	bob_walk_to_point_2,
	bob_walk_to_point_3,
	jeff_wait_for_player_1,
	jeff_talk_to_player_1,
	fred_talk_to_player_1,
	jeff_talk_to_player_2,
	fred_talk_to_player_2,
	jeff_talk_to_player_3,
	fred_talk_to_player_3,
	jeff_talk_to_player_4,
	jeff_fred_walk_to_point_1,
	jeff_talk_to_player_5,
	jeff_wait_for_weapon,
	jeff_fred_walk_to_point_2,
	jeff_fred_walk_to_point_3,
	jeff_walk_to_point_4,
	wait_for_cellar,
	level_2,
	golem_roar,
	golem_battle,
	golem_dead,
	credits_screen_1,
	credits_screen_2,
	credits_screen_3,
	credits_screen_4,
	credits_screen_5,
	credits_screen_6,
	credits_done,
};

// The first step of play, after the title and controls screens.
constexpr step first_step = bob_wait_for_player_1;

// Who the story moves. The player is reported, never commanded.
enum actor : uint8_t { player, bob, jeff, fred, actors, nobody = 0xFF };

// The map's story points (its wanderyn_story entities: a targetname and a number), and the
// portal the golem leaves.
enum point : uint8_t {
	bob_1,
	bob_2,
	bob_3,
	jeff_1,
	jeff_2,
	jeff_3,
	jeff_4,
	fred_1,
	fred_2,
	fred_3,
	load_level_2, // the cellar: the way into the cathedral
	portal,
	points,
	no_point = 0xFF
};

// A wanderyn_story entity's point: "Jeff" 2 is jeff_2, "LoadLevel2" 0 is load_level_2.
inline point point_of(const char * name, int number) {
	struct entry {
		const char * name;
		uint8_t first, count;
	};
	static const entry names[] = { { "Bob", bob_1, 3 }, { "Jeff", jeff_1, 4 }, { "Fred", fred_1, 3 } };
	for (const entry & e : names)
		if (strcmp(name, e.name) == 0)
			return number >= 1 && number <= e.count ? static_cast<point>(e.first + number - 1) : no_point;
	if (strcmp(name, "LoadLevel2") == 0 && number == 0)
		return load_level_2;
	return no_point;
}

enum music : uint8_t { music_cathedral, music_stop, music_battle, music_fallen };

enum class act : uint8_t {
	face, // who turns to target (an actor)
	say, // who speaks line arg, facing the player; the game ducks the music till it's done
	walk, // who walks to point arg
	load_level_2, // into the cathedral
	play, // music arg
	show_portal,
	credits, // fade to the credits
};

struct command {
	act what;
	uint8_t who = nobody, arg = 0, target = nobody;
};

// What the game sees, each think. T is its scalar; a position is x, y, z in its units.
template <typename T> struct facts {
	T pos[actors][3] {};
	bool present[actors] {}; // there and alive; the player is always there in play
	bool speaking[actors] {};
	T at[points][3] {};
	bool has[points] {};
	bool voice_waiting = false; // a line is still playing: the story waits for it
	bool golem = false, golem_roaring = false, golem_dead = false;
};

// The game's space: how long a metre is in T, and which axis is up (Godot y, maps z).
template <typename T> struct space {
	T metre;
	int up;
};

constexpr space<float> godot_space { 1.0f, 1 };
constexpr space<int32_t> map_space { 40 << 16, 2 }; // Q16 map units, z up

// The story's distances, in millimetres.
constexpr int32_t talk_mm = 4000; // a soldier starts talking when the player is this near
constexpr int32_t cellar_mm = 2000; // into the cathedral, this near the cellar's point
constexpr int32_t arrive_mm = 1250; // a soldier has reached a point
constexpr int32_t portal_mm = 4000; // the credits, this near the portal

namespace detail {

template <typename T> using wide = std::conditional_t<std::is_integral_v<T>, int64_t, T>;

// a within mm of b, across the ground only when flat.
template <typename T> bool within(const T * a, const T * b, int32_t mm, bool flat, const space<T> & s) {
	using W = wide<T>;
	W d2 {};
	for (int i = 0; i < 3; ++i) {
		if (flat && i == s.up)
			continue;
		const W d = static_cast<W>(a[i]) - static_cast<W>(b[i]);
		d2 += d * d;
	}
	const W r = static_cast<W>(s.metre) * mm / 1000;
	return d2 < r * r;
}

} // namespace detail

// The story itself: its step, moved on by think().
template <typename T> class machine {
public:
	constexpr explicit machine(const space<T> & s, step at = title_screen) : space_(s), step_(at) {}

	step get_step() const { return step_; }
	// The game moves through the title, controls and credits screens itself.
	void set_step(step s) { step_ = s; }

	// One look at the facts: moves the step on, and fills out with what should happen, up to
	// max_out commands (eight is always enough). Returns how many. The game thinks every tenth
	// of a second (the calculator every frame).
	int think(const facts<T> & f, command * out, int max_out) {
		f_ = &f;
		out_ = out;
		max_ = max_out;
		n_ = 0;
		run();
		return n_;
	}

private:
	const space<T> space_;
	step step_;
	const facts<T> * f_ = nullptr;
	command * out_ = nullptr;
	int max_ = 0, n_ = 0;

	bool here(actor a) const { return f_->present[a]; }
	bool talking(actor a) const { return f_->speaking[a]; }
	bool near_player(actor a, int32_t mm) const {
		return here(a) && here(player) && detail::within(f_->pos[a], f_->pos[player], mm, true, space_);
	}
	// At a point, or nothing to wait for: the actor or the point is missing.
	bool arrived(actor a, point p) const {
		return !here(a) || !f_->has[p] || detail::within(f_->pos[a], f_->at[p], arrive_mm, true, space_);
	}
	bool player_near(point p, int32_t mm, bool flat) const {
		return here(player) && f_->has[p] && detail::within(f_->pos[player], f_->at[p], mm, flat, space_);
	}

	void emit(act what, uint8_t who = nobody, uint8_t arg = 0, uint8_t target = nobody) {
		if (n_ < max_)
			out_[n_++] = { what, who, arg, target };
	}
	void face(actor who, actor target) {
		if (here(who))
			emit(act::face, who, 0, target);
	}
	void say(actor who, int line) {
		if (here(who))
			emit(act::say, who, static_cast<uint8_t>(line), player);
	}
	void walk(actor who, point p) {
		if (here(who) && f_->has[p])
			emit(act::walk, who, p);
	}
	// One soldier speaks to the player, the other turns to him.
	void exchange(actor speaker, actor listener, int line, step next) {
		face(listener, speaker);
		say(speaker, line);
		step_ = next;
	}

	// Jeff and Fred take turns: when the one who spoke last has finished, the other speaks.
	void take_turn() {
		struct turn {
			step at;
			actor speaker, listener;
			uint8_t line;
			step next;
		};
		static constexpr turn turns[] = {
			{ jeff_talk_to_player_1, fred, jeff, 1, fred_talk_to_player_1 },
			{ fred_talk_to_player_1, jeff, fred, 2, jeff_talk_to_player_2 },
			{ jeff_talk_to_player_2, fred, jeff, 2, fred_talk_to_player_2 },
			{ fred_talk_to_player_2, jeff, fred, 3, jeff_talk_to_player_3 },
			{ jeff_talk_to_player_3, fred, jeff, 3, fred_talk_to_player_3 },
			{ fred_talk_to_player_3, jeff, fred, 4, jeff_talk_to_player_4 },
		};
		for (const turn & t : turns)
			if (t.at == step_) {
				if (here(t.listener) && !talking(t.listener))
					exchange(t.speaker, t.listener, t.line, t.next);
				return;
			}
	}
	// At a point that is there: what a lone walker waits for.
	bool reached(actor a, point p) const { return here(a) && f_->has[p] && arrived(a, p); }

	void run() {
		if (f_->voice_waiting)
			return;
		if (step_ == title_screen || step_ == controls_screen || step_ >= credits_screen_1)
			return; // the screens are the game's
		// From anywhere before the cellar, the cellar itself: a player who finds the way in early
		// goes in.
		if (step_ < wait_for_cellar && player_near(load_level_2, cellar_mm, false))
			step_ = wait_for_cellar;

		switch (step_) {
		case bob_wait_for_player_1:
			if (near_player(bob, talk_mm)) {
				say(bob, 1);
				step_ = bob_talk_to_player_1;
			}
			break;
		case bob_talk_to_player_1:
			if (here(bob) && !talking(bob)) {
				walk(bob, bob_1);
				step_ = bob_walk_to_point_1;
			}
			break;
		case bob_walk_to_point_1:
			if (reached(bob, bob_1)) {
				say(bob, 2);
				step_ = bob_talk_to_player_2;
			}
			break;
		case bob_talk_to_player_2:
			if (here(bob) && !talking(bob)) {
				walk(bob, bob_2);
				step_ = bob_walk_to_point_2;
			}
			break;
		case bob_walk_to_point_2:
			if (reached(bob, bob_2)) {
				walk(bob, bob_3);
				step_ = bob_walk_to_point_3;
			}
			break;
		case bob_walk_to_point_3: // Bob walks off; Jeff's turn
			step_ = jeff_wait_for_player_1;
			break;
		case jeff_wait_for_player_1:
			if (near_player(jeff, talk_mm))
				exchange(jeff, fred, 1, jeff_talk_to_player_1);
			break;
		case jeff_talk_to_player_1:
		case fred_talk_to_player_1:
		case jeff_talk_to_player_2:
		case fred_talk_to_player_2:
		case jeff_talk_to_player_3:
		case fred_talk_to_player_3:
			take_turn();
			break;
		case jeff_talk_to_player_4:
			if (here(jeff) && !talking(jeff)) {
				walk(jeff, jeff_1);
				walk(fred, fred_1);
				step_ = jeff_fred_walk_to_point_1;
			}
			break;
		case jeff_fred_walk_to_point_1:
			if (arrived(jeff, jeff_1) && arrived(fred, fred_1)) {
				face(fred, player);
				say(jeff, 5);
				step_ = jeff_talk_to_player_5;
			}
			break;
		case jeff_talk_to_player_5:
			if (here(jeff) && !talking(jeff))
				step_ = jeff_wait_for_weapon;
			break;
		case jeff_wait_for_weapon: // the original waited for a sword; here, for the player to come close
			if (near_player(jeff, talk_mm / 2)) {
				walk(jeff, jeff_2);
				walk(fred, fred_2);
				step_ = jeff_fred_walk_to_point_2;
			}
			break;
		case jeff_fred_walk_to_point_2:
			if (arrived(jeff, jeff_2) && arrived(fred, fred_2)) {
				walk(jeff, jeff_3);
				walk(fred, fred_3);
				step_ = jeff_fred_walk_to_point_3;
			}
			break;
		case jeff_fred_walk_to_point_3:
			if (arrived(jeff, jeff_3) && arrived(fred, fred_3)) {
				walk(jeff, jeff_4);
				step_ = jeff_walk_to_point_4;
			}
			break;
		case jeff_walk_to_point_4:
			if (arrived(jeff, jeff_4))
				step_ = wait_for_cellar;
			break;
		case wait_for_cellar:
			if (player_near(load_level_2, cellar_mm, false)) {
				emit(act::play, nobody, music_cathedral);
				emit(act::load_level_2);
				step_ = level_2;
			}
			break;
		case level_2: // the golem roars when the player comes near
			if (f_->golem && f_->golem_roaring) {
				emit(act::play, nobody, music_stop);
				step_ = golem_roar;
			}
			break;
		case golem_roar:
			if (f_->golem && !f_->golem_roaring) {
				emit(act::play, nobody, music_battle);
				step_ = golem_battle;
			}
			break;
		case golem_battle:
			if (f_->golem && f_->golem_dead) {
				emit(act::play, nobody, music_fallen);
				emit(act::show_portal);
				step_ = golem_dead;
			}
			break;
		case golem_dead:
			if (player_near(portal, portal_mm, true)) {
				emit(act::credits);
				step_ = credits_screen_1;
			}
			break;
		default:
			break;
		}
	}
};

} // namespace story
