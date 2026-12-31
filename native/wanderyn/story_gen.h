// Made by lite-godot's tools/gdsub.py from scripts/story/story.gd, whose host is scripts/story/story_host.gd: edit
// those, not this. gdsub.py --check says whether it is up to date.
//
// Wanderyn's story: its steps, from Bob waiting for the player on the island to the portal after
// the golem, and what moves it from one step to the next. One copy for every build: Godot runs
// this file as it is (scripts/story_manager.gd), and the GBA and calculator builds run the C++
// that extern/lite-godot/tools/gdsub.py makes of it (native/wanderyn/story_gen.h, through native/wanderyn/story.h).
//
// It is written in the subset of GDScript that gdsub.py turns into C++: enums, constants,
// typed variables and functions, if, match, while, for over a range, and calls to the host's
// functions (story_host.gd, and native/wanderyn/story.h for C++), which see the game and act in it.
// A float is a distance in metres. gdsub.py says so, and where, if this file steps outside.
//
// The story only decides. Each think the game tells the host what it sees: where the player,
// the soldiers and the story points are, who is speaking, the golem. run() moves the step on and
// asks the host for what should happen: who speaks which line, who walks where, which music
// plays. The game carries that out with its own voices, scenes and music; a build without
// soldiers (the calculator, at first) reports none and the story waits for them.
#pragma once
#include <stdint.h>

namespace story {

// The steps. The title, controls and credits screens are the game's; the rest are run()'s.
enum Step : uint8_t {
	NONE = 0,
	TITLE_SCREEN = 1,
	CONTROLS_SCREEN = 2,
	BOB_WAIT_FOR_PLAYER_1 = 3,
	BOB_TALK_TO_PLAYER_1 = 4,
	BOB_WALK_TO_POINT_1 = 5,
	BOB_TALK_TO_PLAYER_2 = 6,
	BOB_WALK_TO_POINT_2 = 7,
	BOB_WALK_TO_POINT_3 = 8,
	JEFF_WAIT_FOR_PLAYER_1 = 9,
	JEFF_TALK_TO_PLAYER_1 = 10,
	FRED_TALK_TO_PLAYER_1 = 11,
	JEFF_TALK_TO_PLAYER_2 = 12,
	FRED_TALK_TO_PLAYER_2 = 13,
	JEFF_TALK_TO_PLAYER_3 = 14,
	FRED_TALK_TO_PLAYER_3 = 15,
	JEFF_TALK_TO_PLAYER_4 = 16,
	JEFF_FRED_WALK_TO_POINT_1 = 17,
	JEFF_TALK_TO_PLAYER_5 = 18,
	JEFF_WAIT_FOR_WEAPON = 19,
	JEFF_FRED_WALK_TO_POINT_2 = 20,
	JEFF_FRED_WALK_TO_POINT_3 = 21,
	JEFF_WALK_TO_POINT_4 = 22,
	WAIT_FOR_CELLAR = 23,
	LEVEL_2 = 24,
	GOLEM_ROAR = 25,
	GOLEM_BATTLE = 26,
	GOLEM_DEAD = 27,
	CREDITS_SCREEN_1 = 28,
	CREDITS_SCREEN_2 = 29,
	CREDITS_SCREEN_3 = 30,
	CREDITS_SCREEN_4 = 31,
	CREDITS_SCREEN_5 = 32,
	CREDITS_SCREEN_6 = 33,
	CREDITS_DONE = 34,
};
constexpr int Step_size = 35;
constexpr const char * Step_names[] = { "NONE", "TITLE_SCREEN", "CONTROLS_SCREEN", "BOB_WAIT_FOR_PLAYER_1", "BOB_TALK_TO_PLAYER_1", "BOB_WALK_TO_POINT_1", "BOB_TALK_TO_PLAYER_2", "BOB_WALK_TO_POINT_2", "BOB_WALK_TO_POINT_3", "JEFF_WAIT_FOR_PLAYER_1", "JEFF_TALK_TO_PLAYER_1", "FRED_TALK_TO_PLAYER_1", "JEFF_TALK_TO_PLAYER_2", "FRED_TALK_TO_PLAYER_2", "JEFF_TALK_TO_PLAYER_3", "FRED_TALK_TO_PLAYER_3", "JEFF_TALK_TO_PLAYER_4", "JEFF_FRED_WALK_TO_POINT_1", "JEFF_TALK_TO_PLAYER_5", "JEFF_WAIT_FOR_WEAPON", "JEFF_FRED_WALK_TO_POINT_2", "JEFF_FRED_WALK_TO_POINT_3", "JEFF_WALK_TO_POINT_4", "WAIT_FOR_CELLAR", "LEVEL_2", "GOLEM_ROAR", "GOLEM_BATTLE", "GOLEM_DEAD", "CREDITS_SCREEN_1", "CREDITS_SCREEN_2", "CREDITS_SCREEN_3", "CREDITS_SCREEN_4", "CREDITS_SCREEN_5", "CREDITS_SCREEN_6", "CREDITS_DONE" };

// Who the story moves. The player is seen, never moved.
enum Actor : uint8_t {
	PLAYER = 0,
	BOB = 1,
	JEFF = 2,
	FRED = 3,
};
constexpr int Actor_size = 4;
constexpr const char * Actor_names[] = { "PLAYER", "BOB", "JEFF", "FRED" };

// The map's story points (its wanderyn_story entities, a name and a number: "Jeff" 2 is
// JEFF_2, "LoadLevel2" 0 is LOAD_LEVEL_2), and the portal the golem leaves.
enum Point : uint8_t {
	BOB_1 = 0,
	BOB_2 = 1,
	BOB_3 = 2,
	JEFF_1 = 3,
	JEFF_2 = 4,
	JEFF_3 = 5,
	JEFF_4 = 6,
	FRED_1 = 7,
	FRED_2 = 8,
	FRED_3 = 9,
	LOAD_LEVEL_2 = 10,
	PORTAL = 11,
};
constexpr int Point_size = 12;
constexpr const char * Point_names[] = { "BOB_1", "BOB_2", "BOB_3", "JEFF_1", "JEFF_2", "JEFF_3", "JEFF_4", "FRED_1", "FRED_2", "FRED_3", "LOAD_LEVEL_2", "PORTAL" };

enum Music : uint8_t {
	MUSIC_CATHEDRAL = 0,
	MUSIC_STOP = 1,
	MUSIC_BATTLE = 2,
	MUSIC_FALLEN = 3,
};
constexpr int Music_size = 4;
constexpr const char * Music_names[] = { "MUSIC_CATHEDRAL", "MUSIC_STOP", "MUSIC_BATTLE", "MUSIC_FALLEN" };

// The first step of play, after the title and controls screens.
constexpr Step FIRST_STEP = Step::BOB_WAIT_FOR_PLAYER_1;

template <typename Host> struct Story : Host {
	using real = typename Host::real;
	using Host::Host;

	static constexpr real TALK = Host::lit(4.0); // a soldier starts talking when the player is this near
	static constexpr real FOLLOW = Host::lit(4.0); // Jeff and Fred head out when the player, with the sword, is this near either
	static constexpr real CELLAR = Host::lit(2.0); // into the cathedral, this near the cellar's point
	static constexpr real ARRIVE = Host::lit(1.25); // a soldier has reached a point
	static constexpr real PORTAL_NEAR = Host::lit(4.0); // the credits, this near the portal

	Step step = Step::TITLE_SCREEN;

	// One look at what the host has been told: moves the step on, and asks the host for what
	// should happen. The game thinks every tenth of a second (the calculator every frame).
	void run() {
		if (this->voice_waiting()) {
			return; // a line is still playing: the story waits for it
		}
		if (step == Step::TITLE_SCREEN || step == Step::CONTROLS_SCREEN || step >= Step::CREDITS_SCREEN_1) {
			return; // the screens are the game's
		}
		// From anywhere before the cellar, the cellar itself: a player who finds the way in early
		// goes in, sword or not.
		if (step < Step::WAIT_FOR_CELLAR && player_near(Point::LOAD_LEVEL_2, CELLAR, false)) {
			step = Step::WAIT_FOR_CELLAR;
		}
		switch (step) {
		case Step::BOB_WAIT_FOR_PLAYER_1: {
			if (near_player(Actor::BOB, TALK)) {
				this->say(Actor::BOB, 1);
				step = Step::BOB_TALK_TO_PLAYER_1;
			}
			break;
		}
		case Step::BOB_TALK_TO_PLAYER_1: {
			if (done_talking(Actor::BOB)) {
				this->walk(Actor::BOB, Point::BOB_1);
				step = Step::BOB_WALK_TO_POINT_1;
			}
			break;
		}
		case Step::BOB_WALK_TO_POINT_1: {
			if (reached(Actor::BOB, Point::BOB_1)) {
				this->say(Actor::BOB, 2);
				step = Step::BOB_TALK_TO_PLAYER_2;
			}
			break;
		}
		case Step::BOB_TALK_TO_PLAYER_2: {
			if (done_talking(Actor::BOB)) {
				this->walk(Actor::BOB, Point::BOB_2);
				step = Step::BOB_WALK_TO_POINT_2;
			}
			break;
		}
		case Step::BOB_WALK_TO_POINT_2: {
			if (reached(Actor::BOB, Point::BOB_2)) {
				this->walk(Actor::BOB, Point::BOB_3);
				step = Step::BOB_WALK_TO_POINT_3;
			}
			break;
		}
		case Step::BOB_WALK_TO_POINT_3: { // Bob walks off; Jeff's turn
			step = Step::JEFF_WAIT_FOR_PLAYER_1;
			break;
		}
		case Step::JEFF_WAIT_FOR_PLAYER_1: {
			if (near_player(Actor::JEFF, TALK)) {
				exchange(Actor::JEFF, Actor::FRED, 1, Step::JEFF_TALK_TO_PLAYER_1);
			}
			break;
		}
		// Jeff and Fred take turns: when the one who spoke last has finished, the other speaks.
		case Step::JEFF_TALK_TO_PLAYER_1: {
			take_turn(Actor::FRED, Actor::JEFF, 1, Step::FRED_TALK_TO_PLAYER_1);
			break;
		}
		case Step::FRED_TALK_TO_PLAYER_1: {
			take_turn(Actor::JEFF, Actor::FRED, 2, Step::JEFF_TALK_TO_PLAYER_2);
			break;
		}
		case Step::JEFF_TALK_TO_PLAYER_2: {
			take_turn(Actor::FRED, Actor::JEFF, 2, Step::FRED_TALK_TO_PLAYER_2);
			break;
		}
		case Step::FRED_TALK_TO_PLAYER_2: {
			take_turn(Actor::JEFF, Actor::FRED, 3, Step::JEFF_TALK_TO_PLAYER_3);
			break;
		}
		case Step::JEFF_TALK_TO_PLAYER_3: {
			take_turn(Actor::FRED, Actor::JEFF, 3, Step::FRED_TALK_TO_PLAYER_3);
			break;
		}
		case Step::FRED_TALK_TO_PLAYER_3: {
			take_turn(Actor::JEFF, Actor::FRED, 4, Step::JEFF_TALK_TO_PLAYER_4);
			break;
		}
		case Step::JEFF_TALK_TO_PLAYER_4: {
			if (done_talking(Actor::JEFF)) {
				this->walk(Actor::JEFF, Point::JEFF_1);
				this->walk(Actor::FRED, Point::FRED_1);
				step = Step::JEFF_FRED_WALK_TO_POINT_1;
			}
			break;
		}
		case Step::JEFF_FRED_WALK_TO_POINT_1: {
			if (arrived(Actor::JEFF, Point::JEFF_1) && arrived(Actor::FRED, Point::FRED_1)) {
				this->face(Actor::FRED, Actor::PLAYER);
				this->say(Actor::JEFF, 5);
				step = Step::JEFF_TALK_TO_PLAYER_5;
			}
			break;
		}
		case Step::JEFF_TALK_TO_PLAYER_5: {
			if (done_talking(Actor::JEFF)) {
				step = Step::JEFF_WAIT_FOR_WEAPON;
			}
			break;
		}
		case Step::JEFF_WAIT_FOR_WEAPON: { // till the player is back with the sword from the shack
			if (this->has_sword() && (near_player(Actor::JEFF, FOLLOW) || near_player(Actor::FRED, FOLLOW))) {
				this->walk(Actor::JEFF, Point::JEFF_2);
				this->walk(Actor::FRED, Point::FRED_2);
				step = Step::JEFF_FRED_WALK_TO_POINT_2;
			}
			break;
		}
		case Step::JEFF_FRED_WALK_TO_POINT_2: {
			if (arrived(Actor::JEFF, Point::JEFF_2) && arrived(Actor::FRED, Point::FRED_2)) {
				this->walk(Actor::JEFF, Point::JEFF_3);
				this->walk(Actor::FRED, Point::FRED_3);
				step = Step::JEFF_FRED_WALK_TO_POINT_3;
			}
			break;
		}
		case Step::JEFF_FRED_WALK_TO_POINT_3: {
			if (arrived(Actor::JEFF, Point::JEFF_3) && arrived(Actor::FRED, Point::FRED_3)) {
				this->walk(Actor::JEFF, Point::JEFF_4);
				step = Step::JEFF_WALK_TO_POINT_4;
			}
			break;
		}
		case Step::JEFF_WALK_TO_POINT_4: {
			if (arrived(Actor::JEFF, Point::JEFF_4)) {
				step = Step::WAIT_FOR_CELLAR;
			}
			break;
		}
		case Step::WAIT_FOR_CELLAR: {
			if (player_near(Point::LOAD_LEVEL_2, CELLAR, false)) {
				this->play(Music::MUSIC_CATHEDRAL);
				this->load_level_2();
				step = Step::LEVEL_2;
			}
			break;
		}
		case Step::LEVEL_2: { // the golem roars when the player comes near
			if (this->golem() && this->golem_roaring()) {
				this->play(Music::MUSIC_STOP);
				step = Step::GOLEM_ROAR;
			}
			break;
		}
		case Step::GOLEM_ROAR: {
			if (this->golem() && !this->golem_roaring()) {
				this->play(Music::MUSIC_BATTLE);
				step = Step::GOLEM_BATTLE;
			}
			break;
		}
		case Step::GOLEM_BATTLE: {
			if (this->golem() && this->golem_dead()) {
				this->play(Music::MUSIC_FALLEN);
				this->show_portal();
				step = Step::GOLEM_DEAD;
			}
			break;
		}
		case Step::GOLEM_DEAD: {
			if (player_near(Point::PORTAL, PORTAL_NEAR, true)) {
				this->credits();
				step = Step::CREDITS_SCREEN_1;
			}
			break;
		}
		default:
			break;
		}
	}

	// Near the player, across the ground.
	bool near_player(Actor who, real metres) {
		return this->near_actor(who, Actor::PLAYER, metres);
	}

	// The player near a point, across the ground only when flat.
	bool player_near(Point point, real metres, bool flat) {
		return this->at_point(Actor::PLAYER, point, metres, flat);
	}

	// At a point, or nothing to wait for: the soldier or the point is missing.
	bool arrived(Actor who, Point point) {
		return !this->here(who) || !this->has_point(point) || this->at_point(who, point, ARRIVE, true);
	}

	// Not speaking, or nobody to wait for: he was killed.
	bool done_talking(Actor who) {
		return !this->here(who) || !this->talking(who);
	}

	// At a point that is there: what a lone walker waits for.
	bool reached(Actor who, Point point) {
		return this->here(who) && this->has_point(point) && arrived(who, point);
	}

	// One soldier speaks to the player, the other turns to him.
	void exchange(Actor speaker, Actor listener, int32_t line, Step next) {
		this->face(listener, speaker);
		this->say(speaker, line);
		step = next;
	}

	// When last has finished speaking, speaker says line, and last turns to him.
	void take_turn(Actor speaker, Actor last, int32_t line, Step next) {
		if (done_talking(last)) {
			exchange(speaker, last, line, next);
		}
	}
};

} // namespace story
