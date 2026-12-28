// Wanderyn's story for the native builds: the C++ that native/tools/gdsub.py makes of
// scripts/story/story.gd (story_gen.h, the one copy of the story's steps and what moves them),
// and its host here, which is the twin of scripts/story/story_host.gd. The native game (game.cpp,
// on the calculator and the GBA) and its cast (cast.h) run it; Godot runs story.gd itself.
//
// The story only decides. Each think, the game reports what it sees (facts: where the player,
// the soldiers and the story points are, who is speaking, the golem), and think() moves the
// step on and says what should happen (commands: who speaks which line, who walks where, which
// music plays). The game carries the commands out with its own voices, scenes and music.
//
// Each host function below has its twin in story_host.gd, by the same name, doing the same:
// native/tests/run.sh plays the same scenarios through both, and through this in Q16 too, and
// they must say the same.
//
// Plain C++17 for every target, the GBA and the calculator included: no heap, no exceptions,
// no library beyond <stdint.h>, <string.h> and <type_traits>. Templated on the game's scalar:
// float in metres, y up, as Godot; the native builds' Q16 map units (40 to the metre), y up too.
// The story's own distances (its floats) are whole millimetres here, so it is integer on both.
#pragma once
#include <stdint.h>
#include <string.h>

#include <type_traits>

#include "story_gen.h"

namespace story {

constexpr int actors = Actor_size;
constexpr int points = Point_size;
constexpr Actor nobody = static_cast<Actor>(0xFF);
constexpr Point no_point = static_cast<Point>(0xFF);

// A wanderyn_story entity's point, by the rule story_manager.gd's has: "Jeff" 2 is JEFF_2,
// "LoadLevel2" 0 is LOAD_LEVEL_2.
inline Point point_of(const char * name, int number) {
	if (strcmp(name, "LoadLevel2") == 0)
		return number == 0 ? LOAD_LEVEL_2 : no_point;
	if (number < 0 || number > 9)
		return no_point;
	char key[16];
	size_t n = 0;
	for (; name[n] && n < sizeof key - 3; ++n)
		key[n] = name[n] >= 'a' && name[n] <= 'z' ? static_cast<char>(name[n] - 'a' + 'A') : name[n];
	key[n++] = '_';
	key[n++] = static_cast<char>('0' + number);
	key[n] = 0;
	for (int p = 0; p < points; ++p)
		if (p != PORTAL && strcmp(Point_names[p], key) == 0)
			return static_cast<Point>(p);
	return no_point;
}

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
	bool sword = false; // the player holds a sword
};

// The game's space: how long a metre is in T, and which axis is up (y; a BSP's own is z).
template <typename T> struct space {
	T metre;
	int up;
};

constexpr space<float> godot_space { 1.0f, 1 };
constexpr space<int32_t> map_space { 40 << 16, 1 }; // Q16 map units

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

// The story's host: what story.gd's run() can ask and do, as story_host.gd's functions.
template <typename T> class host {
public:
	// The story's floats: whole millimetres, from its metres at compile time.
	using real = int32_t;
	static constexpr real lit(double metres) { return static_cast<real>(metres * 1000 + (metres < 0 ? -0.5 : 0.5)); }

	constexpr explicit host(const space<T> & s) : space_(s) {}

protected:
	bool voice_waiting() const { return f_->voice_waiting; }
	bool here(Actor a) const { return f_->present[a]; }
	bool talking(Actor a) const { return f_->speaking[a]; }
	bool has_point(Point p) const { return f_->has[p]; }
	// Both there, and nearer than mm across the ground.
	bool near_actor(Actor a, Actor b, real mm) const {
		return here(a) && here(b) && detail::within(f_->pos[a], f_->pos[b], mm, true, space_);
	}
	// There, the point there too, and nearer to it than mm: across the ground only when flat.
	bool at_point(Actor a, Point p, real mm, bool flat) const {
		return here(a) && has_point(p) && detail::within(f_->pos[a], f_->at[p], mm, flat, space_);
	}
	bool has_sword() const { return f_->sword; }
	bool golem() const { return f_->golem; }
	bool golem_roaring() const { return f_->golem_roaring; }
	bool golem_dead() const { return f_->golem_dead; }

	void face(Actor who, Actor target) {
		if (here(who))
			emit(act::face, who, 0, target);
	}
	void say(Actor who, int32_t line) {
		if (here(who))
			emit(act::say, who, static_cast<uint8_t>(line), PLAYER);
	}
	void walk(Actor who, Point p) {
		if (here(who) && has_point(p))
			emit(act::walk, who, p);
	}
	void play(Music m) { emit(act::play, nobody, m); }
	void load_level_2() { emit(act::load_level_2); }
	void show_portal() { emit(act::show_portal); }
	void credits() { emit(act::credits); }

	// A think's facts, and where its commands go.
	void begin(const facts<T> & f, command * out, int max_out) {
		f_ = &f;
		out_ = out;
		max_ = max_out;
		n_ = 0;
	}
	int said() const { return n_; }

private:
	const space<T> space_;
	const facts<T> * f_ = nullptr;
	command * out_ = nullptr;
	int max_ = 0, n_ = 0;

	void emit(act what, uint8_t who = nobody, uint8_t arg = 0, uint8_t target = nobody) {
		if (n_ < max_)
			out_[n_++] = { what, who, arg, target };
	}
};

// The story itself, on its host: its step, moved on by think().
template <typename T> class machine : public Story<host<T>> {
public:
	explicit machine(const space<T> & s, Step at = TITLE_SCREEN) : Story<host<T>>(s) { this->step = at; }

	Step get_step() const { return this->step; }
	// The game moves through the title, controls and credits screens itself.
	void set_step(Step s) { this->step = s; }

	// One look at the facts: moves the step on, and fills out with what should happen, up to
	// max_out commands (eight is always enough). Returns how many. The game thinks every tenth
	// of a second (the calculator every frame).
	int think(const facts<T> & f, command * out, int max_out) {
		this->begin(f, out, max_out);
		this->run();
		return this->said();
	}
};

} // namespace story
