extends "story_host.gd"
## Wanderyn's story: its steps, from Bob waiting for the player on the island to the portal after
## the golem, and what moves it from one step to the next. One copy for every build: Godot runs
## this file as it is (scripts/story_manager.gd), and the GBA and calculator builds run the C++
## that extern/lite-godot/tools/gdsub.py makes of it (native/wanderyn/story_gen.h, through native/wanderyn/story.h).
##
## It is written in the subset of GDScript that gdsub.py turns into C++: enums, constants,
## typed variables and functions, if, match, while, for over a range, and calls to the host's
## functions (story_host.gd, and native/wanderyn/story.h for C++), which see the game and act in it.
## A float is a distance in metres. gdsub.py says so, and where, if this file steps outside.
##
## The story only decides. Each think the game tells the host what it sees: where the player,
## the soldiers and the story points are, who is speaking, the golem. run() moves the step on and
## asks the host for what should happen: who speaks which line, who walks where, which music
## plays. The game carries that out with its own voices, scenes and music; a build without
## soldiers (the calculator, at first) reports none and the story waits for them.

## The steps. The title, controls and credits screens are the game's; the rest are run()'s.
enum Step {
	NONE,
	TITLE_SCREEN,
	CONTROLS_SCREEN,
	BOB_WAIT_FOR_PLAYER_1,
	BOB_TALK_TO_PLAYER_1,
	BOB_WALK_TO_POINT_1,
	BOB_TALK_TO_PLAYER_2,
	BOB_WALK_TO_POINT_2,
	BOB_WALK_TO_POINT_3,
	JEFF_WAIT_FOR_PLAYER_1,
	JEFF_TALK_TO_PLAYER_1,
	FRED_TALK_TO_PLAYER_1,
	JEFF_TALK_TO_PLAYER_2,
	FRED_TALK_TO_PLAYER_2,
	JEFF_TALK_TO_PLAYER_3,
	FRED_TALK_TO_PLAYER_3,
	JEFF_TALK_TO_PLAYER_4,
	JEFF_FRED_WALK_TO_POINT_1,
	JEFF_TALK_TO_PLAYER_5,
	JEFF_WAIT_FOR_WEAPON,
	JEFF_FRED_WALK_TO_POINT_2,
	JEFF_FRED_WALK_TO_POINT_3,
	JEFF_WALK_TO_POINT_4,
	WAIT_FOR_CELLAR,
	LEVEL_2,
	GOLEM_ROAR,
	GOLEM_BATTLE,
	GOLEM_DEAD,
	CREDITS_SCREEN_1,
	CREDITS_SCREEN_2,
	CREDITS_SCREEN_3,
	CREDITS_SCREEN_4,
	CREDITS_SCREEN_5,
	CREDITS_SCREEN_6,
	CREDITS_DONE,
}

## Who the story moves. The player is seen, never moved.
enum Actor { PLAYER, BOB, JEFF, FRED }

## The map's story points (its wanderyn_story entities, a name and a number: "Jeff" 2 is
## JEFF_2, "LoadLevel2" 0 is LOAD_LEVEL_2), and the portal the golem leaves.
enum Point {
	BOB_1,
	BOB_2,
	BOB_3,
	JEFF_1,
	JEFF_2,
	JEFF_3,
	JEFF_4,
	FRED_1,
	FRED_2,
	FRED_3,
	LOAD_LEVEL_2,  # the cellar: the way into the cathedral
	PORTAL,
}

enum Music { MUSIC_CATHEDRAL, MUSIC_STOP, MUSIC_BATTLE, MUSIC_FALLEN }

## The first step of play, after the title and controls screens.
const FIRST_STEP := Step.BOB_WAIT_FOR_PLAYER_1

const TALK := 4.0  # a soldier starts talking when the player is this near
const FOLLOW := 4.0  # Jeff and Fred head out when the player, with the sword, is this near either
const CELLAR := 2.0  # into the cathedral, this near the cellar's point
const ARRIVE := 1.25  # a soldier has reached a point
const PORTAL_NEAR := 4.0  # the credits, this near the portal

var step: Step = Step.TITLE_SCREEN


## One look at what the host has been told: moves the step on, and asks the host for what
## should happen. The game thinks every tenth of a second (the calculator every frame).
func run() -> void:
	if voice_waiting():
		return  # a line is still playing: the story waits for it
	if step == Step.TITLE_SCREEN or step == Step.CONTROLS_SCREEN or step >= Step.CREDITS_SCREEN_1:
		return  # the screens are the game's
	# From anywhere before the cellar, the cellar itself: a player who finds the way in early
	# goes in, sword or not.
	if step < Step.WAIT_FOR_CELLAR and player_near(Point.LOAD_LEVEL_2, CELLAR, false):
		step = Step.WAIT_FOR_CELLAR

	match step:
		Step.BOB_WAIT_FOR_PLAYER_1:
			if near_player(Actor.BOB, TALK):
				say(Actor.BOB, 1)
				step = Step.BOB_TALK_TO_PLAYER_1
		Step.BOB_TALK_TO_PLAYER_1:
			if done_talking(Actor.BOB):
				walk(Actor.BOB, Point.BOB_1)
				step = Step.BOB_WALK_TO_POINT_1
		Step.BOB_WALK_TO_POINT_1:
			if reached(Actor.BOB, Point.BOB_1):
				say(Actor.BOB, 2)
				step = Step.BOB_TALK_TO_PLAYER_2
		Step.BOB_TALK_TO_PLAYER_2:
			if done_talking(Actor.BOB):
				walk(Actor.BOB, Point.BOB_2)
				step = Step.BOB_WALK_TO_POINT_2
		Step.BOB_WALK_TO_POINT_2:
			if reached(Actor.BOB, Point.BOB_2):
				walk(Actor.BOB, Point.BOB_3)
				step = Step.BOB_WALK_TO_POINT_3
		Step.BOB_WALK_TO_POINT_3:  # Bob walks off; Jeff's turn
			step = Step.JEFF_WAIT_FOR_PLAYER_1
		Step.JEFF_WAIT_FOR_PLAYER_1:
			if near_player(Actor.JEFF, TALK):
				exchange(Actor.JEFF, Actor.FRED, 1, Step.JEFF_TALK_TO_PLAYER_1)
		# Jeff and Fred take turns: when the one who spoke last has finished, the other speaks.
		Step.JEFF_TALK_TO_PLAYER_1:
			take_turn(Actor.FRED, Actor.JEFF, 1, Step.FRED_TALK_TO_PLAYER_1)
		Step.FRED_TALK_TO_PLAYER_1:
			take_turn(Actor.JEFF, Actor.FRED, 2, Step.JEFF_TALK_TO_PLAYER_2)
		Step.JEFF_TALK_TO_PLAYER_2:
			take_turn(Actor.FRED, Actor.JEFF, 2, Step.FRED_TALK_TO_PLAYER_2)
		Step.FRED_TALK_TO_PLAYER_2:
			take_turn(Actor.JEFF, Actor.FRED, 3, Step.JEFF_TALK_TO_PLAYER_3)
		Step.JEFF_TALK_TO_PLAYER_3:
			take_turn(Actor.FRED, Actor.JEFF, 3, Step.FRED_TALK_TO_PLAYER_3)
		Step.FRED_TALK_TO_PLAYER_3:
			take_turn(Actor.JEFF, Actor.FRED, 4, Step.JEFF_TALK_TO_PLAYER_4)
		Step.JEFF_TALK_TO_PLAYER_4:
			if done_talking(Actor.JEFF):
				walk(Actor.JEFF, Point.JEFF_1)
				walk(Actor.FRED, Point.FRED_1)
				step = Step.JEFF_FRED_WALK_TO_POINT_1
		Step.JEFF_FRED_WALK_TO_POINT_1:
			if arrived(Actor.JEFF, Point.JEFF_1) and arrived(Actor.FRED, Point.FRED_1):
				face(Actor.FRED, Actor.PLAYER)
				say(Actor.JEFF, 5)
				step = Step.JEFF_TALK_TO_PLAYER_5
		Step.JEFF_TALK_TO_PLAYER_5:
			if done_talking(Actor.JEFF):
				step = Step.JEFF_WAIT_FOR_WEAPON
		Step.JEFF_WAIT_FOR_WEAPON:  # till the player is back with the sword from the shack
			if has_sword() and (near_player(Actor.JEFF, FOLLOW) or near_player(Actor.FRED, FOLLOW)):
				walk(Actor.JEFF, Point.JEFF_2)
				walk(Actor.FRED, Point.FRED_2)
				step = Step.JEFF_FRED_WALK_TO_POINT_2
		Step.JEFF_FRED_WALK_TO_POINT_2:
			if arrived(Actor.JEFF, Point.JEFF_2) and arrived(Actor.FRED, Point.FRED_2):
				walk(Actor.JEFF, Point.JEFF_3)
				walk(Actor.FRED, Point.FRED_3)
				step = Step.JEFF_FRED_WALK_TO_POINT_3
		Step.JEFF_FRED_WALK_TO_POINT_3:
			if arrived(Actor.JEFF, Point.JEFF_3) and arrived(Actor.FRED, Point.FRED_3):
				walk(Actor.JEFF, Point.JEFF_4)
				step = Step.JEFF_WALK_TO_POINT_4
		Step.JEFF_WALK_TO_POINT_4:
			if arrived(Actor.JEFF, Point.JEFF_4):
				step = Step.WAIT_FOR_CELLAR
		Step.WAIT_FOR_CELLAR:
			if player_near(Point.LOAD_LEVEL_2, CELLAR, false):
				play(Music.MUSIC_CATHEDRAL)
				load_level_2()
				step = Step.LEVEL_2
		Step.LEVEL_2:  # the golem roars when the player comes near
			if golem() and golem_roaring():
				play(Music.MUSIC_STOP)
				step = Step.GOLEM_ROAR
		Step.GOLEM_ROAR:
			if golem() and not golem_roaring():
				play(Music.MUSIC_BATTLE)
				step = Step.GOLEM_BATTLE
		Step.GOLEM_BATTLE:
			if golem() and golem_dead():
				play(Music.MUSIC_FALLEN)
				show_portal()
				step = Step.GOLEM_DEAD
		Step.GOLEM_DEAD:
			if player_near(Point.PORTAL, PORTAL_NEAR, true):
				credits()
				step = Step.CREDITS_SCREEN_1


## Near the player, across the ground.
func near_player(who: Actor, metres: float) -> bool:
	return near_actor(who, Actor.PLAYER, metres)


## The player near a point, across the ground only when flat.
func player_near(point: Point, metres: float, flat: bool) -> bool:
	return at_point(Actor.PLAYER, point, metres, flat)


## At a point, or nothing to wait for: the soldier or the point is missing.
func arrived(who: Actor, point: Point) -> bool:
	return not here(who) or not has_point(point) or at_point(who, point, ARRIVE, true)


## Not speaking, or nobody to wait for: he was killed.
func done_talking(who: Actor) -> bool:
	return not here(who) or not talking(who)


## At a point that is there: what a lone walker waits for.
func reached(who: Actor, point: Point) -> bool:
	return here(who) and has_point(point) and arrived(who, point)


## One soldier speaks to the player, the other turns to him.
func exchange(speaker: Actor, listener: Actor, line: int, next: Step) -> void:
	face(listener, speaker)
	say(speaker, line)
	step = next


## When last has finished speaking, speaker says line, and last turns to him.
func take_turn(speaker: Actor, last: Actor, line: int, next: Step) -> void:
	if done_talking(last):
		exchange(speaker, last, line, next)
