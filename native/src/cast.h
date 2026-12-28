// What a map's things do on a native build: the story's soldiers (Bob, Jeff and Fred on the
// island), where the map puts them, the story's commands carried out (walking to its points,
// turning, speaking) and what the story sees of them; and its props, which stand where the map
// puts them (the lifeboat and the weapons, which fall into place in the game, on the ground), and
// its fires (its wanderyn_effect fires, and each wall torch's own), which burn; and its
// darklings, whose brain is the game's own (darkling_gen.h), with bodies here; and the player's oar,
// sword or crossbow (whose bolts fly here). Who picks up what, what a swing does and how a blow lands are the game's own rules
// too (pickup_gen.h, weapon_gen.h, health_gen.h), with their bodies here. All are drawn as sprites. The game's scripts/soldier.gd, story_manager.gd and level_loader.gd do
// this in Godot; this is the same as far as a demo needs. Soldiers and darklings are bodies in the
// player's own world (walk_player.h's simulator), each moved by pmove toward the velocity the
// story or its brain asks for, as the game's creatures are (creature.gd: a PmoveCharacter3D): so
// they meet the map, each other and the player, and the player meets them. A line is a caption
// shown for as long as the game's recording of it plays. The portal's frame always stands; its swirl
// shows when the story says (when the golem dies).
#pragma once
#include <stdint.h>
#include <string.h>

#include "angle.h"
#include "darkling_gen.h"
#include "golem_gen.h"
#include "ground_trace.h"
#include "health_gen.h"
#include "lines_gen.h"
#include "map.h"
#include "pickup_gen.h"
#include "render.h"
#include "sprites.h"
#include "story.h"
#include "walk_player.h"
#include "weapon_gen.h"

namespace cast {

constexpr int32_t metre = 40 << 16; // Q16 map units
// sin of a (1024 to a turn), Q14: a quarter wave by its own Taylor series, plenty for placing.
inline int32_t sin1024(int a) {
	a &= 1023;
	const bool neg = a >= 512;
	a &= 511;
	if (a > 256)
		a = 512 - a;
	// x in radians, Q14: a 2 pi / 1024
	const int64_t x = int64_t(a) * 102944 / 1024; // 2 pi in Q14 is 102944
	const int64_t x2 = x * x >> 14, x3 = x2 * x >> 14, x5 = x3 * x2 >> 14, x7 = x5 * x2 >> 14;
	const int32_t s = static_cast<int32_t>(x - x3 / 6 + x5 / 120 - x7 / 5040);
	return neg ? -s : s;
}
constexpr int32_t walk_speed = metre * 13 / 8, run_speed = metre * 19 / 4; // a second: soldier.gd's
constexpr int32_t arrive = metre; // soldier.gd's target_distance: stops this near a point
constexpr int turn_rate = 5; // soldier.gd's turn_speed: the yaw closes this much of the gap a second

// How long each recorded line lasts, ms (assets/voices/<name>Line<n>.ogg), from line 1.
inline uint32_t line_ms(story::Actor who, int line) {
	static constexpr uint16_t bob[] = { 15900, 11300, 1600 };
	static constexpr uint16_t jeff[] = { 3800, 6500, 7000, 7000, 2600, 5500, 1900 };
	static constexpr uint16_t fred[] = { 1500, 3500, 1000, 1000 };
	const uint16_t * t = who == story::BOB ? bob : who == story::JEFF ? jeff : fred;
	const int n = who == story::BOB ? 3 : who == story::JEFF ? 7 : 4;
	return line >= 1 && line <= n ? t[line - 1] : 2000;
}

// What each recorded line says, from line 1: scripts/story/lines.gd's, through lines_gen.h.
inline const char * line_text(story::Actor who, int line) { return lines::text(who, line); }

// The game's models face their local +X; level_loader.gd turns each a quarter turn on from its
// entity's yaw, so their sprites' +Z (row 0) faces the yaw less a quarter turn.
constexpr int model_facing = 256;

class troupe;

// A soldier's or darkling's body in the player's world: pmove's player, its box hull 1's (as the
// player's), and the world as it sees it (the shared simulator, itself left out of its traces).
// See troupe::move_body.
struct body {
	walk_player::player_world world {};
	pmove::player mover {};
	bool in = false; // in the simulator: added since it was last made
	// Its last tick left it where it was, still on dry ground, wanting to go nowhere: pmove's next
	// would too, while nothing comes near (troupe::move_body).
	bool settled = false;
};
// The box's centre is this far over the feet (pmove's feet_below_origin, hull 1's).
constexpr int32_t body_feet = pmove::feet_below_origin << 16;

struct prop {
	int sheet = -1;
	int32_t pos[3] {}; // Q16 map units: where its origin stands
	int yaw = 0; // 1024 to a turn: its sprite's row 0
	bool shown = true;
	const char * weapon = nullptr; // "Oar", "Sword" or "Crossbow": the player picks it up
	int32_t damage = 0; // a weapon's blow or bolt, thousandths (sword.tscn's 2, oar.tscn's 1, crossbow.gd's 4)
	uint32_t swing_ms = 0; // how long a use lasts
	bool shoots = false; // the crossbow: its blow is a bolt (troupe::fire)
	int held_sheet = -1; // a weapon's, as the player holds it: on the screen
	bool near = false; // the player within its reach, last step
	bool burns = false; // a fire: its frames loop, each fire at its own place in them
	bool swirl = false; // the portal's swirl: shown when the story says

	// The pickup brain's body (scripts/item.gd's): the player alone takes it, dropping what they
	// held, and it never comes back.
	troupe * world = nullptr;
	int index = 0;
	bool toucher_alive() const { return true; }
	bool give();
	int32_t respawn_time() const { return 0; }
	void disappear() { shown = false; }
	void reappear() { shown = true; }
	pickup::brain<prop> grab;
};
constexpr int max_props = 48;

// What the player can pick up and use (scenes/entities/oar.tscn, sword.tscn, crossbow.tscn): the
// blow's harm, and how long a use lasts (the melee swing as before; the crossbow's fire animation).
// And its sheet as the player holds it (render_sprites.gd's held weapons, drawn on the screen).
struct weapon_kind {
	const char * kind;
	int32_t damage; // thousandths
	uint32_t swing_ms;
	bool shoots;
	const char * held;
};
constexpr weapon_kind weapon_kinds[] = {
	{ "Oar", 1000, 500, false, "Heldoar" },
	{ "Sword", 2000, 500, false, "Heldsword" },
	{ "Crossbow", 4000, 483, true, "Heldbow" },
};

// A crossbow bolt (crossbow.gd's arrow), or a rock the golem throws (golem.gd's): straight, with
// no gravity, until it meets the level or a body, or five seconds pass; then its burst (a bolt's)
// or puff of smoke (a rock's) shows a while.
struct bolt {
	int32_t pos[3] {}; // Q16 map units: its tip
	int32_t was[3] {}; // pos at the tick before, to draw it between
	int32_t vel[3] {}; // Q16 map units a second
	int32_t damage = 0; // thousandths, the crossbow's
	uint32_t age_ms = 0; // flying, or since it burst
	bool flying = false, burst = false;
	bool rock = false; // the golem's: it hurts nobody here (the game's player has no health)
};
constexpr int max_bolts = 8;
constexpr int32_t bolt_speed = 25 * metre; // crossbow.gd's 25 m/s
constexpr int32_t bolt_splash = metre * 4 / 5; // crossbow.gd's 0.8 m: the original's 32 unit box
constexpr uint32_t bolt_life_ms = 5000, burst_ms = 400, smoke_ms = 750;

// A wall torch's fire, from the torch's origin (scenes/entities/torch.tscn's Flame): up, and out
// along the torch's +Z (its sprite's row 0), in Q16 map units.
constexpr int32_t torch_fire_up = metre * 6 / 5, torch_fire_out = metre * 13 / 20;
constexpr int32_t swirl_up = metre * 9 / 5; // portal_sprite.gd's setup: its middle over its entity

constexpr uint32_t soldier_gone_ms = 5000; // creature.gd's die(): queue_free five seconds on
// A soldier's fall reaches further forward than his cell, so render_sprites.gd draws it FALL_BACK
// back along his +Z: drawn this far forward again, it lands where he fell.
constexpr int32_t soldier_fall_forward = metre * 3 / 5;
struct soldier {
	bool here = false;
	int sheet = -1;
	int32_t pos[3] {}; // the feet, Q16 map units
	int32_t was[3] {}; // pos at the tick before, to draw him between
	int yaw = 0; // 1024 to a turn, Q8 (yaw >> 8 is the renderer's)
	story::Point going = story::no_point;
	story::Actor facing = story::nobody; // turns to them while standing
	uint8_t line = 0; // speaking it while speak_ms is left
	uint32_t speak_ms = 0, anim_ms = 0;
	sprites::anim anim = sprites::idle;
	int32_t vel[3] {}; // Q16 map units a second
	body physical;

	// The health brain's body (scripts/creature.gd's and soldier.gd's): a darkling's blow, and
	// it falls (life.dead), and lies there till it's gone, soldier_gone_ms on, as in Godot.
	uint32_t dead_ms = 0; // since it fell
	void hit() {}
	void die() {
		speak_ms = 0;
		anim = sprites::die;
		anim_ms = dead_ms = 0;
	}
	health::brain<soldier> life;
};

// How long each animation a darkling plays once lasts, ms (its model's, darkling.glb).
inline uint32_t darkling_once_ms(sprites::anim a) {
	return a == sprites::stand ? 580 : a == sprites::attack ? 725 : a == sprites::leap || a == sprites::die ? 967 : 0;
}

// A darkling's body: what its brain (scripts/darkling/darkling_brain.gd) sees and does, as
// scripts/darkling.gd's in Godot. It moves as a body in the player's world (troupe::move_body).
struct darkling_body {
	using real = int32_t; // the brain's: millimetres and milliseconds

	troupe * world = nullptr;
	bool here = false; // on this map, and not yet gone after dying
	bool hidden = false; // waiting unseen
	int sheet = -1;
	int32_t pos[3] {}, spawn[3] {}; // the feet, Q16 map units
	int32_t was[3] {}; // pos at the tick before, to draw it between
	int32_t vel[3] {}; // Q16 map units a second
	int yaw = 0; // 1024 to a turn, Q8
	bool gravity = true, floor = false, wall = false; // floor and wall: the last move's
	body physical;
	int8_t target = -1; // a story::Actor, or -1
	int8_t named = -1; // who it goes for first
	uint32_t dead_ms = 0;
	sprites::anim anim = sprites::idle;
	uint32_t anim_ms = 0;
	bool once = false; // anim plays once
	darkling::brain<darkling_body> mind;
	health::brain<darkling_body> life;

	// The health brain's body (scripts/creature.gd's): hurt, it turns on the player, whose blows
	// alone reach it here; dead (life.dead), it falls, and is gone five seconds on.
	void hit() { target = story::PLAYER; }
	void die() {
		vel[0] = vel[1] = vel[2] = 0;
		play(sprites::die, true);
	}

	bool has_target() const;
	real distance_to_target() const;
	real target_distance_from_spawn() const;
	bool sees_target() const;
	bool on_ground() const { return floor; }
	bool rolled_into_something();
	real height_above_spawn() const;
	bool animation_over() const { return once && anim_ms >= darkling_once_ms(anim); }
	real animation_time() const { return static_cast<real>(anim_ms); }

	void drop_dead_target();
	void target_player() { target = story::PLAYER; }
	void choose_target();
	void hide_away();
	void fall_from_sky();
	void roll_toward_target();
	void land();
	void stand_up() {
		if (anim != sprites::stand)
			play(sprites::stand, true);
	}
	void stop() { vel[0] = vel[1] = 0; }
	void face_target(real dt);
	void walk_toward_target();
	void animate(int32_t a) { // darkling::Anim
		const sprites::anim want = a == darkling::WALKING ? sprites::run : sprites::idle;
		if (anim != want || once)
			play(want, false);
	}
	void strike() { play(sprites::attack, true); }
	void leap();
	void hurt_target(real reach);

	void play(sprites::anim a, bool play_once) {
		anim = a;
		once = play_once;
		anim_ms = 0;
	}
	int column() const {
		return sprites::column_of(sheet, anim, anim_ms, once);
	}
};
constexpr int max_darklings = 16;

// How long the golem's animations that play once last (golem.tscn's): its roar, throw and fall.
inline uint32_t golem_once_ms(sprites::anim a) { return a == sprites::roar ? 2900 : a == sprites::attack || a == sprites::die ? 967 : 0; }

// The golem's body: what its brain (scripts/golem/golem_brain.gd) sees and does, as
// scripts/golem.gd's in Godot. It moves as a body in the player's world, and goes for the player
// alone.
struct golem_body {
	using real = int32_t; // the brain's: millimetres and milliseconds

	troupe * world = nullptr;
	bool here = false; // on this map
	int sheet = -1;
	int32_t pos[3] {}; // the feet, Q16 map units
	int32_t was[3] {}; // pos at the tick before, to draw it between
	int32_t vel[3] {}; // Q16 map units a second
	int yaw = 0; // 1024 to a turn, Q8
	body physical;
	bool target = false; // the player
	sprites::anim anim = sprites::idle;
	uint32_t anim_ms = 0;
	bool once = false; // anim plays once
	golem::brain<golem_body> mind;
	health::brain<golem_body> life;

	// The health brain's body (scripts/golem.gd's): hurt, it turns on the player; dead, it falls
	// and stays where it fell.
	void hit() { target = true; }
	void die() {
		vel[0] = vel[1] = vel[2] = 0;
		play(sprites::die, true);
		mind.fall();
	}

	bool has_target() const;
	real distance_to_target() const;
	bool animation_over() const { return once && anim_ms >= golem_once_ms(anim); }

	void target_player() { target = true; }
	void stop() { vel[0] = vel[1] = 0; }
	void face_target(real dt);
	void walk_toward_target();
	void animate(int32_t a) { // golem::Anim, looped
		const sprites::anim want = a == golem::WALKING ? sprites::run : sprites::idle;
		if (anim != want || once)
			play(want, false);
	}
	void play_once(int32_t a) { play(a == golem::ROARING ? sprites::roar : sprites::attack, true); }
	uint32_t speak_ms = 0; // its "ROAR!" captioned this much longer, as a soldier's line
	void roar() { speak_ms = golem_once_ms(sprites::roar); }
	void throw_rock();

	void play(sprites::anim a, bool play_once) {
		anim = a;
		once = play_once;
		anim_ms = 0;
	}
	int column() const { return sprites::column_of(sheet, anim, anim_ms, once); }
};
// Its walk (golem.gd's 1.75 m/s), and its height for a bolt (its capsule's 4 m, 0.4 m round).
constexpr int32_t golem_walk = metre * 7 / 4, golem_height = metre * 4, golem_half = metre * 2 / 5;

class troupe {
public:
	// The player's world (walk.h's, made anew at each generation): the soldiers' and darklings'
	// bodies go in it at the next step.
	void use_world(walk_player::player_world * w, uint32_t generation) {
		world_ = w;
		world_gen_ = generation;
	}

	// The map's soldiers and props (a map without any has none), on its ground.
	void enter(const uint8_t * blob) {
		world_made_ = UINT32_MAX;
		for (soldier & s : cast_)
			s = soldier {};
		num_props_ = 0;
		num_darklings_ = 0;
		golem_ = golem_body {};
		has_swirl_ = false;
		held_ = -1;
		swing_ms_ = 0;
		for (bolt & b : bolts_)
			b = bolt {};
		blade_.world = this;
		blow_ = weapon::brain<blade> {};
		blow_.body = &blade_;
		const map::ground * g = map::ground_of(blob);
		has_ground_ = g != nullptr;
		if (g) {
			floor_ = ground_trace::field_of(*g, 0);
			water_ = ground_trace::water_level(*g).raw;
		}
		int n;
		const map::thing * t = map::things(blob, n);
		for (int i = 0; i < n; i++) {
			const int yaw = (t[i].yaw - model_facing) & 1023;
			if (strcmp(t[i].kind, "Soldier") == 0) {
				const story::Actor who = who_of(t[i].name);
				if (who == story::nobody)
					continue;
				soldier & s = cast_[who];
				s.here = true;
				s.life.body = &s;
				s.life.health = 1000; // soldier.gd's 1
				s.sheet = sprites::sheet_of(t[i].name);
				memcpy(s.pos, t[i].pos, sizeof s.pos);
				s.pos[2] = feet_at(s.pos);
				s.yaw = yaw << 8;
			} else if (strcmp(t[i].kind, "Darkling") == 0) {
				if (num_darklings_ == max_darklings)
					continue;
				darkling_body & d = darklings_[num_darklings_++];
				d = darkling_body {};
				d.world = this;
				d.mind.body = &d;
				d.life.body = &d;
				d.life.health = 2000; // darkling.gd's 2
				d.here = true;
				d.sheet = sprites::sheet_of("Darkling");
				memcpy(d.pos, t[i].pos, sizeof d.pos);
				d.pos[2] = feet_at(d.pos);
				memcpy(d.spawn, d.pos, sizeof d.spawn);
				d.yaw = yaw << 8;
				d.named = static_cast<int8_t>(strcmp(t[i].name, "Player") == 0 ? story::PLAYER : who_of(t[i].name));
				d.mind.start(t[i].body == 1); // only body 1 falls from the sky (darkling.gd's setup)
			} else if (strcmp(t[i].kind, "Golem") == 0) {
				golem_body & g = golem_;
				g.world = this;
				g.mind.body = &g;
				g.life.body = &g;
				g.life.health = 40000; // golem.gd's 40
				g.here = true;
				g.sheet = sprites::sheet_of("Golem");
				memcpy(g.pos, t[i].pos, sizeof g.pos);
				g.pos[2] = feet_at(g.pos);
				g.yaw = yaw << 8;
			} else if (strcmp(t[i].kind, "Effect") == 0) {
				// A tall torch's fire or a campfire; a wall torch's comes with the torch. The
				// portal's swirl (type 3) hangs over it (portal_sprite.gd's 1.8 m), hidden till the
				// story shows it; where the effect is, is the story's portal point.
				static const char * const fires[] = { nullptr, "Tallfire", "Campfire" };
				if (t[i].body >= 1 && t[i].body <= 2)
					add_fire(fires[t[i].body], t[i].pos);
				if (t[i].body == 3) {
					memcpy(swirl_, t[i].pos, sizeof swirl_);
					has_swirl_ = true;
					const int32_t at[3] = { t[i].pos[0], t[i].pos[1], t[i].pos[2] + swirl_up };
					if (prop * p = add_fire("Swirl", at)) {
						p->swirl = true;
						p->shown = false;
					}
				}
			} else if (num_props_ < max_props) {
				prop & p = props_[num_props_];
				p = prop {};
				p.sheet = sprites::sheet_of(t[i].kind);
				if (p.sheet < 0)
					continue;
				num_props_++;
				memcpy(p.pos, t[i].pos, sizeof p.pos);
				p.yaw = yaw;
				arm(p, t[i].kind);
				if (strcmp(t[i].kind, "Torch") == 0) {
					const int32_t at[3] = { p.pos[0] + mul(torch_fire_out, cos1024(yaw)),
					                        p.pos[1] + mul(torch_fire_out, sin1024(yaw)), p.pos[2] + torch_fire_up };
					add_fire("Torchfire", at);
				}
				// What falls into place in the game (its RigidBody3D) falls here too, to the first
				// floor under it: the map's solid, or the ground or the water.
				if (p.weapon || strcmp(t[i].kind, "Lifeboat") == 0)
					drop(p.pos);
			}
		}
	}

	// The player holds a weapon of this kind ("Oar", "Sword" or "Crossbow"; none for null), as
	// though picked up: the one they held on the last map (StoryManager.player_weapon's, which
	// player.gd's _restore_weapon equips on the next).
	void carry(const char * kind) {
		if (!kind || num_props_ == max_props)
			return;
		prop & p = props_[num_props_];
		p = prop {};
		p.sheet = sprites::sheet_of(kind);
		arm(p, kind);
		if (!p.weapon)
			return;
		num_props_++;
		p.grab.taken();
		held_ = p.index;
	}

	// The player uses what they hold (scripts/weapon.gd's use()), from eye looking yaw and pitch
	// (1024 to a turn, as the camera's): the oar or the sword hurts every darkling within reach of
	// their chest; the crossbow fires a bolt that way. Nothing while the last use lasts, or with
	// nothing held.
	void swing(const int32_t eye[3], int yaw, int pitch) {
		memcpy(aim_eye_, eye, sizeof aim_eye_);
		aim_yaw_ = yaw;
		aim_pitch_ = pitch;
		if (held_ >= 0 && facts_)
			blow_.use();
	}

	// What the golem is doing (its brain's state, golem::State_names), and its health in
	// thousandths; null if there is none. For the simulator.
	const char * golem_report(int32_t & health) const {
		health = golem_.life.health;
		return golem_.here ? golem::State_names[golem_.mind.state] : nullptr;
	}
	// What each darkling is doing, a letter each for its brain's state ("W" waiting, "R" rolling,
	// "C" chasing...), "x" dead, "-" gone, into out (ended by a zero); how many. For the simulator.
	int darklings_report(char * out, int size) const {
		int n = 0;
		for (; n < num_darklings_ && n < size - 1; n++) {
			const darkling_body & d = darklings_[n];
			out[n] = !d.here ? '-' : d.life.dead ? 'x' : "SWRTICAJD"[d.mind.state];
		}
		out[n] = 0;
		return n;
	}
	// A hash of everyone's state, h on (FNV-1a): where each body is and faces, its brain's state
	// and its health, the bolts, the dice and the clock. For the simulator's check that the world
	// ticks the same at any frame rate.
	uint64_t hash(uint64_t h) const {
		auto mix = [&](int64_t v) {
			for (int i = 0; i < 8; i++, v >>= 8)
				h = (h ^ static_cast<uint8_t>(v)) * 1099511628211ull;
		};
		auto mix3 = [&](const int32_t * v) { mix(v[0]), mix(v[1]), mix(v[2]); };
		for (const soldier & s : cast_)
			mix3(s.pos), mix(s.yaw), mix(s.life.health), mix(s.anim_ms);
		for (int i = 0; i < num_darklings_; i++) {
			const darkling_body & d = darklings_[i];
			mix3(d.pos), mix(d.yaw), mix(d.here), mix(d.mind.state), mix(d.life.health), mix(d.anim_ms);
		}
		mix3(golem_.pos), mix(golem_.yaw), mix(golem_.mind.state), mix(golem_.life.health);
		for (const bolt & b : bolts_)
			mix3(b.pos), mix(b.flying), mix(b.age_ms);
		mix(held_), mix(swing_ms_), mix(seed_), mix(clock_ms_);
		return h;
	}
	// The nearest live darkling (shown) or golem within reach map units across the ground that an
	// eye at eye can see: nothing of the level, the ground or another body between it and the
	// foe's chest, which goes into out. False if none. For the autopilot: the farther aren't
	// traced, which on the GBA would take it much of a frame.
	bool nearest_foe(const int32_t eye[3], int32_t out[3], bool & is_golem, int32_t reach) const {
		const int64_t r = int64_t(reach) << 8;
		int64_t best = r * r + 1;
		auto consider = [&](const int32_t feet[3], int32_t up, bool g) {
			const int32_t chest[3] = { feet[0], feet[1], feet[2] + up };
			const int64_t dx = (int64_t(chest[0]) - eye[0]) >> 8, dy = (int64_t(chest[1]) - eye[1]) >> 8;
			if (dx * dx + dy * dy >= best || !sees(eye, chest))
				return;
			best = dx * dx + dy * dy;
			memcpy(out, chest, sizeof chest);
			is_golem = g;
		};
		for (int n = 0; n < num_darklings_; n++)
			if (darklings_[n].here && !darklings_[n].hidden && !darklings_[n].life.dead)
				consider(darklings_[n].pos, metre * 3 / 4, false);
		if (golem_.here && !golem_.life.dead)
			consider(golem_.pos, golem_height / 2, true);
		return best <= r * r;
	}
	// Whether the line from eye to at is clear, or stops on a body at at (the foe's own).
	bool sees(const int32_t eye[3], const int32_t at[3]) const {
		if (!world_)
			return true;
		using pmove::F;
		F a[3], e[3];
		for (int i = 0; i < 3; i++) {
			a[i] = F::from_raw(eye[i]);
			e[i] = F::from_raw(at[i]);
		}
		const pmove::trace_result tr = world_->probe(a, e);
		if (!tr.hit)
			return true;
		const int64_t dx = (int64_t(tr.endpos[0].raw) - at[0]) >> 16, dy = (int64_t(tr.endpos[1].raw) - at[1]) >> 16;
		return dx * dx + dy * dy < 40 * 40; // on the foe's own body
	}
	// Where a weapon of this kind lies, not yet taken, into out; false if none. For the simulator.
	bool weapon_at(const char * kind, int32_t out[3]) const {
		for (int i = 0; i < num_props_; i++)
			if (props_[i].weapon && props_[i].shown && i != held_ && strcmp(props_[i].weapon, kind) == 0) {
				memcpy(out, props_[i].pos, 3 * sizeof(int32_t));
				return true;
			}
		return false;
	}
	// What the player holds ("Oar", "Sword"), or null.
	const char * held_name() const { return held_ < 0 ? nullptr : props_[held_].weapon; }
	// The darklings the last swing hit.
	int hits() const { return hits_; }
	bool swinging() const { return blow_.busy; }

	// Anything to draw: the renderer then keeps depth even without ground (render.h's keep_depth).
	bool has_sprites() const {
		for (int a = story::BOB; a < story::actors; a++)
			if (cast_[a].here && cast_[a].sheet >= 0)
				return true;
		return num_props_ > 0 || num_darklings_ > 0 || golem_.here;
	}

	// What the story sees: the soldiers there, where, and who is speaking.
	void report(story::facts<int32_t> & f) const {
		f.voice_waiting = false;
		for (int a = story::BOB; a < story::actors; a++) {
			const soldier & s = cast_[a];
			f.present[a] = s.here && !s.life.dead;
			f.speaking[a] = f.present[a] && s.speak_ms > 0;
			f.voice_waiting |= f.speaking[a];
			memcpy(f.pos[a], s.pos, sizeof s.pos);
		}
		f.has[story::PORTAL] = has_swirl_; // story_manager.gd's: the portal sprite's place
		memcpy(f.at[story::PORTAL], swirl_, sizeof swirl_);
		f.golem = golem_.here;
		f.golem_roaring = golem_.here && golem_.mind.state == golem::ROAR;
		f.golem_dead = golem_.here && golem_.life.dead;
	}

	// A command of the story's for a soldier; the rest are the game's.
	void obey(const story::command & c) {
		if (c.who < story::BOB || c.who >= story::actors || !cast_[c.who].here || cast_[c.who].life.dead)
			return;
		soldier & s = cast_[c.who];
		switch (c.what) {
		case story::act::face:
			s.facing = static_cast<story::Actor>(c.target);
			break;
		case story::act::say:
			s.line = c.arg;
			s.speak_ms = line_ms(static_cast<story::Actor>(c.who), c.arg);
			s.facing = static_cast<story::Actor>(c.target);
			break;
		case story::act::walk:
			s.going = static_cast<story::Point>(c.arg);
			s.facing = story::nobody;
			break;
		default:
			break;
		}
	}
	// The story's commands for the scene rather than a soldier: show_portal shows the swirl (the
	// portal's frame, a prop, stands from the start).
	void see(const story::command & c) {
		if (c.what == story::act::show_portal)
			for (int i = 0; i < num_props_; i++)
				if (props_[i].swirl)
					props_[i].shown = true;
	}

	// One tick of dt_ms on: walking, turning, speaking, animating. f: where everyone and every
	// point is. Where each was before it is kept, for visible() to draw them between.
	void step(uint32_t dt_ms, const story::facts<int32_t> & f) {
		for (soldier & s : cast_)
			memcpy(s.was, s.pos, sizeof s.was);
		for (int i = 0; i < num_darklings_; i++)
			memcpy(darklings_[i].was, darklings_[i].pos, sizeof darklings_[i].was);
		memcpy(golem_.was, golem_.pos, sizeof golem_.was);
		for (bolt & b : bolts_)
			memcpy(b.was, b.pos, sizeof b.was);
		clock_ms_ += dt_ms;
		facts_ = &f;
		if (world_ && world_gen_ != world_made_) // the world is new: everyone's body in it again
			embody();
		if (swing_ms_) {
			swing_ms_ = swing_ms_ > dt_ms ? swing_ms_ - dt_ms : 0;
			if (!swing_ms_)
				blow_.finished();
		}
		for (int i = 0; i < num_props_; i++)
			if (props_[i].weapon)
				props_[i].grab.think(static_cast<int32_t>(dt_ms));
		pick_up();
		step_darklings(dt_ms);
		step_golem(dt_ms);
		step_bolts(dt_ms);
		for (int a = story::BOB; a < story::actors; a++) {
			soldier & s = cast_[a];
			s.life.think(static_cast<int32_t>(dt_ms));
			if (s.here && s.life.dead) { // falling, then lying there
				park(s.physical);
				s.anim_ms += dt_ms;
				s.dead_ms = s.dead_ms < soldier_gone_ms ? s.dead_ms + dt_ms : soldier_gone_ms;
			}
			if (!s.here || s.life.dead)
				continue;
			s.speak_ms = s.speak_ms > dt_ms ? s.speak_ms - dt_ms : 0;
			const sprites::anim was = s.anim;
			int32_t speed = 0;
			const int32_t * to = nullptr; // what to turn toward
			s.vel[0] = s.vel[1] = 0;
			if (s.going != story::no_point && f.has[s.going]) {
				const int32_t * p = f.at[s.going];
				const int64_t dx = int64_t(p[0]) - s.pos[0], dy = int64_t(p[1]) - s.pos[1];
				const int64_t d = isqrt(dx * dx + dy * dy);
				if (d < arrive) {
					s.going = story::no_point;
				} else { // soldier.gd's: at its walk or run straight at the point
					speed = d > 2 * arrive ? run_speed : walk_speed;
					s.vel[0] = static_cast<int32_t>(dx * speed / d);
					s.vel[1] = static_cast<int32_t>(dy * speed / d);
					to = p;
				}
			}
			move_body(s.physical, s.pos, s.vel, dt_ms, true, nullptr, nullptr);
			if (!to && s.facing != story::nobody && f.present[s.facing])
				to = f.pos[s.facing];
			if (to)
				turn(s.yaw, angle_of(int64_t(to[0]) - s.pos[0], int64_t(to[1]) - s.pos[1]), dt_ms);
			s.anim = speed ? sprites::run : s.speak_ms ? sprites::talk : sprites::idle;
			if (s.anim != was)
				s.anim_ms = 0;
			// Walking plays the run slower, as far as the feet go.
			s.anim_ms += speed == walk_speed ? dt_ms * 13 / 38 : dt_ms;
		}
	}

	// The most sprites visible() gives: every soldier, darkling and prop, the golem, the bolts'
	// spots (four to a flying bolt), and what the player holds.
	static constexpr int max_bodies = story::actors + max_props + max_darklings + 1; // and the golem
	static constexpr int max_visible = max_bodies + 4 * max_bolts + 1;

	// Where to draw what was at was a tick ago and is at now: a (Q16) of the way between; or at now
	// if it went further than anything goes in a tick (it was put there: it came, or a bolt flew
	// from a new place).
	static void between(const int32_t was[3], const int32_t now[3], int32_t a, int32_t out[3]) {
		int64_t d[3];
		for (int i = 0; i < 3; i++) {
			d[i] = int64_t(now[i]) - was[i];
			if (d[i] > 2 * metre || d[i] < -2 * metre) {
				memcpy(out, now, 3 * sizeof out[0]);
				return;
			}
		}
		for (int i = 0; i < 3; i++)
			out[i] = was[i] + static_cast<int32_t>((d[i] * a) >> 16);
	}

	// The soldiers', darklings', golem's and props' sprites as seen from eye, the farthest first,
	// then the bolts' and rocks' spots, and last what the player holds, on the screen (held,
	// swinging through its attack while a use lasts), into out (room for max_visible): what the
	// platform draws with the frame (platform.h's sprites_ahead). Returns how many.
	//
	// a (Q16): how far the frame is from the tick before to the last, each body drawn that far
	// between where it was and where it is.
	int visible(const int32_t eye[3], int32_t a, sprites::item * out) const {
		struct item {
			int sheet, column, yaw;
			int32_t pos[3];
		} items[max_bodies];
		struct rank {
			int64_t dist;
			int item;
		} order[max_bodies]; // sorted, where moving the items would be slow
		int n = 0;
		auto add = [&](int sheet, int column, int yaw, const int32_t * pos) {
			const int64_t dx = int64_t(pos[0]) - eye[0], dy = int64_t(pos[1]) - eye[1];
			const int32_t ax = static_cast<int32_t>(dx >> 8), ay = static_cast<int32_t>(dy >> 8);
			const int64_t dist = int64_t(ax) * ax + int64_t(ay) * ay;
			items[n] = item { sheet, column, yaw, { pos[0], pos[1], pos[2] } };
			int i = n;
			for (; i > 0 && order[i - 1].dist < dist; i--)
				order[i] = order[i - 1];
			order[i] = rank { dist, n++ };
		};
		for (int a = story::BOB; a < story::actors; a++) {
			const soldier & s = cast_[a];
			if (!s.here || s.sheet < 0 || (s.life.dead && s.dead_ms >= soldier_gone_ms))
				continue;
			int32_t pos[3];
			between(s.was, s.pos, a, pos);
			if (!s.life.dead) {
				add(s.sheet, sprites::column_of(s.sheet, s.anim, s.anim_ms), s.yaw >> 8, pos);
				continue;
			}
			// Fallen: forward along his +Z, which faces his yaw less a quarter turn (model_facing).
			const int z_yaw = ((s.yaw >> 8) - model_facing) & 1023;
			const int32_t at[3] = { pos[0] + mul(soldier_fall_forward, cos1024(z_yaw)),
				                    pos[1] + mul(soldier_fall_forward, sin1024(z_yaw)), pos[2] };
			add(s.sheet, sprites::column_of(s.sheet, s.anim, s.anim_ms, true), s.yaw >> 8, at);
		}
		for (int i = 0; i < num_darklings_; i++) {
			const darkling_body & d = darklings_[i];
			if (d.here && !d.hidden && d.sheet >= 0) {
				int32_t pos[3];
				between(d.was, d.pos, a, pos);
				add(d.sheet, d.column(), d.yaw >> 8, pos);
			}
		}
		if (golem_.here && golem_.sheet >= 0) {
			int32_t pos[3];
			between(golem_.was, golem_.pos, a, pos);
			add(golem_.sheet, golem_.column(), golem_.yaw >> 8, pos);
		}
		for (int i = 0; i < num_props_; i++)
			if (props_[i].shown) // each fire 211 ms on from the one before, so they don't flicker as one
				add(props_[i].sheet, props_[i].burns ? sprites::column_of(props_[i].sheet, sprites::idle, clock_ms_ + 211 * i) : 0,
				    props_[i].yaw, props_[i].pos);
		for (int i = 0; i < n; i++) {
			sprites::item & o = out[i];
			const item & it = items[order[i].item];
			o = sprites::item {};
			o.sheet = static_cast<int16_t>(it.sheet);
			o.column = static_cast<int16_t>(it.column);
			o.dir = static_cast<uint8_t>(sprites::dir_of(it.yaw, it.pos, eye));
			memcpy(o.feet, it.pos, sizeof o.feet);
		}
		// The bolts over them, small enough not to need sorting: a pale tip and a wooden shaft a
		// tenth of a metre a spot behind it; a burst grows and fades (the game's CrossbowExplode).
		auto spot = [&](const int32_t * pos, int32_t radius, uint16_t colour, bool glow = false, int level = 256) {
			sprites::item & o = out[n++];
			o = sprites::item {};
			o.sheet = sprites::spot_sheet;
			memcpy(o.feet, pos, sizeof o.feet);
			o.radius = radius;
			o.colour = colour;
			o.glow = glow;
			o.level = static_cast<int16_t>(level);
		};
		for (const bolt & bt : bolts_) {
			bolt b = bt;
			between(bt.was, bt.pos, a, b.pos);
			if (b.rock && b.flying) {
				// The game's is a fifth of a metre across, a grey pixel or two before a grey wall here, and
				// across the room in a few frames: so three times that, pale stone lit from above in a dark
				// rim, with a puff of dust a metre behind it (once it has flown so far).
				const int32_t ago = b.age_ms < 40 ? static_cast<int32_t>(b.age_ms) : 40;
				int32_t at[3];
				for (int i = 0; i < 3; i++)
					at[i] = b.pos[i] - b.vel[i] / 1000 * ago;
				spot(at, metre / 4, 0x5ACB, true, 224);
				spot(b.pos, metre * 3 / 10, 0x1082);
				spot(b.pos, metre / 4, 0xA4F0);
				const int32_t top[3] = { b.pos[0], b.pos[1], b.pos[2] + metre * 2 / 25 };
				spot(top, metre * 3 / 20, 0xDE98);
			} else if (b.rock && b.burst) { // its puff of smoke (the game's SmokeBallHL), growing and fading
				const int32_t grown = static_cast<int32_t>(b.age_ms * 256 / smoke_ms);
				spot(b.pos, metre * 2 / 5 + mul(metre * 4 / 5, grown << 6), 0x4208, true, 256 - grown);
			} else if (b.flying) {
				spot(b.pos, metre / 25, 0xCE5A);
				for (int k = 1; k <= 3; k++) {
					const int32_t at[3] = { b.pos[0] - b.vel[0] / 250 * k, b.pos[1] - b.vel[1] / 250 * k, b.pos[2] - b.vel[2] / 250 * k };
					spot(at, metre / 33, 0x6A86);
				}
			} else if (b.burst) {
				const int32_t grown = static_cast<int32_t>(b.age_ms * 256 / burst_ms);
				spot(b.pos, metre * 3 / 10 + mul(metre / 2, grown << 6), 0x8242, true, 256 - grown);
			}
		}
		if (held_ >= 0 && props_[held_].held_sheet >= 0) {
			const prop & p = props_[held_];
			sprites::item & o = out[n++];
			o = sprites::item {};
			o.sheet = static_cast<int16_t>(p.held_sheet);
			o.column = static_cast<int16_t>(swing_ms_ ? sprites::column_through(p.held_sheet, sprites::attack, p.swing_ms - swing_ms_, p.swing_ms)
			                                          : sprites::column_of(p.held_sheet, sprites::idle, 0));
		}
		return n;
	}

	// While someone speaks: "BOB: " and the line, wrapped into rows, at most rows_max of them
	// (up to caption_rows), paged through as the recording plays. Returns how many rows; 0 when
	// nobody speaks.
	static constexpr int caption_cols = 29, caption_rows = 3;
	int caption(char (&out)[caption_rows][caption_cols + 1], int rows_max = caption_rows) const {
		static const char * const names[] = { "", "BOB: ", "JEFF: ", "FRED: " };
		rows_max = rows_max < 1 ? 1 : rows_max > caption_rows ? caption_rows : rows_max;
		if (golem_.here && golem_.speak_ms && !golem_.life.dead) { // its roar, while it lasts: one row
			strcpy(out[0], "GOLEM: ");
			strcat(out[0], lines::golem_roar);
			return 1;
		}
		for (int a = story::BOB; a < story::actors; a++) {
			const soldier & s = cast_[a];
			if (!s.here || !s.speak_ms)
				continue;
			char said[256];
			size_t n = strlen(names[a]), t = strlen(line_text(static_cast<story::Actor>(a), s.line));
			t = t < sizeof said - n ? t : sizeof said - n - 1;
			memcpy(said, names[a], n);
			memcpy(said + n, line_text(static_cast<story::Actor>(a), s.line), t);
			said[n + t] = 0;
			// Where each row starts and how long it is, breaking at the last space that fits.
			constexpr int most = 12;
			const char * start[most];
			int len[most], rows = 0;
			for (const char * c = said; *c && rows < most; rows++) {
				int l = static_cast<int>(strlen(c));
				if (l > caption_cols) {
					l = caption_cols;
					while (l > 0 && c[l] != ' ')
						l--;
					if (l == 0)
						l = caption_cols;
				}
				start[rows] = c;
				len[rows] = l;
				for (c += l; *c == ' ';)
					c++;
			}
			const int pages = (rows + rows_max - 1) / rows_max;
			const uint32_t whole = line_ms(static_cast<story::Actor>(a), s.line);
			const uint32_t gone = whole > s.speak_ms ? whole - s.speak_ms : 0;
			int page = static_cast<int>(uint64_t(gone) * pages / (whole ? whole : 1));
			page = page < pages ? page : pages - 1;
			int shown = 0;
			for (int r = page * rows_max; r < rows && shown < rows_max; r++, shown++) {
				memcpy(out[shown], start[r], static_cast<size_t>(len[r]));
				out[shown][len[r]] = 0;
			}
			return shown;
		}
		return 0;
	}

	const soldier & operator[](story::Actor a) const { return cast_[a]; }

private:
	friend struct darkling_body;
	friend struct golem_body;
	soldier cast_[story::actors];
	prop props_[max_props];
	int num_props_ = 0;
	darkling_body darklings_[max_darklings];
	int num_darklings_ = 0;
	golem_body golem_;
	int32_t swirl_[3] {}; // the portal's swirl (wanderyn_effect type 3): the story's portal point
	bool has_swirl_ = false;
	const story::facts<int32_t> * facts_ = nullptr; // this step's: where the player is
	int held_ = -1; // the prop the player holds
	uint32_t swing_ms_ = 0;
	int hits_ = 0;
	// The weapon brain's body (scripts/weapon.gd's): the swing lasts its time, and the blow hurts
	// every darkling within reach of the player's chest.
	struct blade {
		troupe * world = nullptr;
		void swing() { world->swing_ms_ = world->props_[world->held_].swing_ms; }
		void strike() { world->props_[world->held_].shoots ? world->fire() : world->strike(); }
	};
	friend struct blade;
	friend struct prop;
	blade blade_;
	weapon::brain<blade> blow_;
	uint32_t seed_ = 12345; // the darklings' dice
	walk_player::player_world * world_ = nullptr; // the player's (use_world), null till given
	uint32_t world_gen_ = 0, world_made_ = UINT32_MAX; // its making now, and when we last embodied

	bolt bolts_[max_bolts];
	int32_t aim_eye_[3] {}; // where the last use looked from, and which way
	int aim_yaw_ = 0, aim_pitch_ = 0;
	static constexpr int32_t weapon_reach = metre * 3 / 2; // scripts/weapon.gd's attack_range
	static constexpr int32_t pickup_reach = metre * 13 / 10; // item.gd's 1 m, to the player's side
	// The player's origin is the middle of its box: its feet are half the box's 72 units under.
	static constexpr int32_t player_half = 36 << 16;
	static constexpr int32_t player_chest_up = metre * 3 / 2 - player_half; // weapon.gd: feet + 1.5 m
	// Two bodies this near across the ground touch: their boxes (hull 1's, 0.8 m across) meet at
	// 0.8 m side on and 1.13 m corner on.
	static constexpr int32_t touch = metre * 6 / 5;

	// The oar and the sword: picked up as the player comes within reach (item.gd's area), what
	// they held dropped at their feet.
	void pick_up() {
		const int32_t * o = facts_->pos[story::PLAYER];
		for (int i = 0; i < num_props_; i++) {
			prop & p = props_[i];
			const bool near = p.weapon && distance(o, p.pos, true) < pickup_reach &&
			                  o[2] - player_half - p.pos[2] < 2 * metre && p.pos[2] - o[2] < 2 * metre;
			if (near && !p.near) // coming into its reach (item.gd's body_entered)
				p.grab.touched();
			p.near = near;
		}
	}

	// The player holds prop i (prop::give, the pickup brain's), dropping what they held at their
	// feet, where they stand within its reach already.
	void hold(int i) {
		const int32_t * o = facts_->pos[story::PLAYER];
		if (held_ >= 0) {
			prop & was = props_[held_];
			was.shown = true;
			was.pos[0] = o[0];
			was.pos[1] = o[1];
			was.pos[2] = o[2] - player_half;
			was.grab.dropped();
			was.near = true;
		}
		held_ = i;
	}

	// The blow of what the player holds (scripts/weapon.gd's _do_attack): every darkling within
	// reach of their chest is hurt.
	void strike() {
		const int32_t damage = props_[held_].damage;
		int32_t chest[3];
		memcpy(chest, facts_->pos[story::PLAYER], sizeof chest);
		chest[2] += player_chest_up;
		hits_ = 0;
		for (int i = 0; i < num_darklings_; i++) {
			darkling_body & d = darklings_[i];
			if (!d.here || d.hidden || d.life.dead)
				continue;
			const int32_t centre[3] = { d.pos[0], d.pos[1], d.pos[2] + metre * 3 / 4 };
			if (distance(chest, centre, false) < weapon_reach && d.life.hurt(damage))
				hits_++;
		}
		const int32_t centre[3] = { golem_.pos[0], golem_.pos[1], golem_.pos[2] + metre * 3 / 4 };
		if (golem_.here && distance(chest, centre, false) < weapon_reach && hurt_golem(damage))
			hits_++;
	}

	// A free bolt (or rock): one not in flight nor showing its burst, else the oldest.
	bolt & free_bolt() {
		bolt * b = &bolts_[0];
		for (bolt & c : bolts_)
			if (!c.flying && !c.burst) {
				b = &c;
				break;
			} else if (c.age_ms > b->age_ms) {
				b = &c;
			}
		*b = bolt {};
		b->flying = true;
		return *b;
	}

	// The crossbow's shot (crossbow.gd's _fire_arrow): a bolt from a tenth of a metre ahead of the
	// eye, along the look, at 25 m/s.
	void fire() {
		const int32_t across = cos1024(aim_pitch_);
		const int32_t dir[3] = { mul(across, cos1024(aim_yaw_)), mul(across, sin1024(aim_yaw_)), sin1024(aim_pitch_) };
		bolt & b = free_bolt();
		b.damage = props_[held_].damage;
		for (int i = 0; i < 3; i++) {
			b.pos[i] = aim_eye_[i] + mul(metre / 10, dir[i]);
			b.vel[i] = mul(bolt_speed, dir[i]);
		}
		hits_ = 0;
	}

	// The golem's throw (golem.gd's _spawn_rock): a rock from its hand (2.5 m up, a metre behind
	// it and half a metre to its right, as the game has it) at 25 m/s, aimed from 2.5 m up its
	// middle at half a metre up the player.
	void throw_rock(const golem_body & g) {
		if (!facts_)
			return;
		const int y = g.yaw >> 8;
		const int32_t fx = cos1024(y), fy = sin1024(y); // Q14: the way it faces
		int32_t at[3];
		feet_of(story::PLAYER, at);
		at[2] += metre / 2;
		const int64_t d[3] = { int64_t(at[0]) - g.pos[0], int64_t(at[1]) - g.pos[1],
			                   int64_t(at[2]) - (g.pos[2] + metre * 5 / 2) };
		const int64_t l = length(d[0], d[1], d[2]);
		if (!l)
			return;
		bolt & b = free_bolt();
		b.rock = true;
		b.pos[0] = g.pos[0] - mul(metre, fx) + mul(metre / 2, fy);
		b.pos[1] = g.pos[1] - mul(metre, fy) - mul(metre / 2, fx);
		b.pos[2] = g.pos[2] + metre * 5 / 2;
		for (int i = 0; i < 3; i++)
			b.vel[i] = static_cast<int32_t>(d[i] * bolt_speed / l);
	}

	// Each bolt or rock flies on, stopped by the first thing it meets, the level or a body: a
	// bolt's trace leaves the player out (the player's world), a rock's the golem (its own); and a
	// bolt meets the golem's whole height, taller than its body's box.
	void step_bolts(uint32_t dt_ms) {
		using pmove::F;
		for (bolt & b : bolts_) {
			b.age_ms += dt_ms;
			if (b.burst && b.age_ms >= (b.rock ? smoke_ms : burst_ms))
				b.burst = false;
			if (!b.flying)
				continue;
			int32_t to[3];
			for (int i = 0; i < 3; i++)
				to[i] = b.pos[i] + static_cast<int32_t>(int64_t(b.vel[i]) * dt_ms / 1000);
			walk_player::player_world * through = b.rock ? (golem_.physical.in ? &golem_.physical.world : nullptr) : world_;
			bool met = false, golem_struck = false;
			if (through) {
				F a[3], e[3];
				for (int i = 0; i < 3; i++) {
					a[i] = F::from_raw(b.pos[i]);
					e[i] = F::from_raw(to[i]);
				}
				const pmove::trace_result tr = through->probe(a, e);
				if (tr.hit) {
					met = true;
					for (int i = 0; i < 3; i++)
						to[i] = tr.endpos[i].raw;
				}
			}
			if (!b.rock && golem_.here && !golem_.life.dead) { // a little wider than its body, which may have stopped the trace
				constexpr int32_t slack = 2 << 16;
				const int32_t lo[3] = { golem_.pos[0] - golem_half - slack, golem_.pos[1] - golem_half - slack, golem_.pos[2] - slack };
				const int32_t hi[3] = { golem_.pos[0] + golem_half + slack, golem_.pos[1] + golem_half + slack,
					                    golem_.pos[2] + golem_height + slack };
				if (segment_box(b.pos, to, lo, hi, to)) {
					met = true;
					golem_struck = true;
				}
			}
			memcpy(b.pos, to, sizeof to);
			if (met) {
				b.flying = false;
				b.burst = true;
				b.age_ms = 0;
				if (!b.rock)
					burst(b.pos, b.damage, golem_struck);
			} else if (b.age_ms >= bolt_life_ms) {
				b.flying = false;
			}
		}
	}

	// Where the segment a to b first enters the box lo to hi (Q16 map units), into at; false if it
	// misses it. at may be b.
	static bool segment_box(const int32_t a[3], const int32_t b[3], const int32_t lo[3], const int32_t hi[3], int32_t at[3]) {
		int64_t enter = 0, leave = 1 << 16; // Q16 of the way along
		for (int i = 0; i < 3; i++) {
			const int64_t d = int64_t(b[i]) - a[i];
			if (!d) {
				if (a[i] < lo[i] || a[i] > hi[i])
					return false;
				continue;
			}
			int64_t t0 = ((int64_t(lo[i]) - a[i]) << 16) / d, t1 = ((int64_t(hi[i]) - a[i]) << 16) / d;
			if (t0 > t1) {
				const int64_t t = t0;
				t0 = t1;
				t1 = t;
			}
			enter = t0 > enter ? t0 : enter;
			leave = t1 < leave ? t1 : leave;
			if (enter > leave)
				return false;
		}
		const int32_t from[3] = { a[0], a[1], a[2] };
		for (int i = 0; i < 3; i++)
			at[i] = from[i] + static_cast<int32_t>(((int64_t(b[i]) - from[i]) * enter) >> 16);
		return true;
	}

	// Where a bolt stopped (crossbow.gd's _on_arrow_hit): whoever it struck is hurt, and every
	// other darkling and soldier whose feet are within the splash too. Each body a box over its
	// feet (place_mover's), so the one whose box the bolt is at is the one it struck; the golem,
	// struck when the bolt met its height (step_bolts).
	void burst(const int32_t at[3], int32_t damage, bool golem_struck) {
		auto struck = [&](const int32_t feet[3]) {
			constexpr int32_t half = 16 << 16, height = 72 << 16, slack = 2 << 16; // hull 1's box
			return at[0] - feet[0] < half + slack && feet[0] - at[0] < half + slack && at[1] - feet[1] < half + slack &&
			       feet[1] - at[1] < half + slack && at[2] > feet[2] - slack && at[2] < feet[2] + height + slack;
		};
		auto hurt = [&](const int32_t feet[3], auto & life) {
			if (!life.dead && (struck(feet) || distance(feet, at, false) <= bolt_splash) && life.hurt(damage))
				hits_++;
		};
		for (int i = 0; i < num_darklings_; i++) {
			darkling_body & d = darklings_[i];
			if (d.here && !d.hidden)
				hurt(d.pos, d.life);
		}
		for (int a = story::BOB; a < story::actors; a++)
			if (cast_[a].here)
				hurt(cast_[a].pos, cast_[a].life);
		if (golem_.here && (golem_struck || distance(golem_.pos, at, false) <= bolt_splash) && hurt_golem(damage))
			hits_++;
	}

	// A blow or bolt on the golem: none lands till its roar is over (golem.gd's take_damage).
	bool hurt_golem(int32_t damage) { return !golem_.life.dead && golem_.mind.can_be_hurt() && golem_.life.hurt(damage); }

	// The golem: its brain thinks, then it moves; dead, it stays where it fell, with no body.
	void step_golem(uint32_t dt_ms) {
		golem_body & g = golem_;
		if (!g.here)
			return;
		g.life.think(static_cast<int32_t>(dt_ms));
		g.anim_ms += dt_ms;
		g.speak_ms = g.speak_ms > dt_ms ? g.speak_ms - dt_ms : 0;
		if (g.life.dead) {
			park(g.physical);
			return;
		}
		g.mind.think(static_cast<int32_t>(dt_ms));
		move_body(g.physical, g.pos, g.vel, dt_ms, true, nullptr, nullptr);
	}

	// Every darkling: its brain thinks, then it moves; then whoever an attacking one touches is
	// hurt (creature.gd's _check_attack_collision).
	void step_darklings(uint32_t dt_ms) {
		for (int i = 0; i < num_darklings_; i++) {
			darkling_body & d = darklings_[i];
			if (!d.here)
				continue;
			d.life.think(static_cast<int32_t>(dt_ms));
			d.anim_ms += dt_ms;
			if (d.life.dead) { // creature.gd's die(): no body from the blow on, gone five seconds on
				park(d.physical);
				d.dead_ms += dt_ms;
				d.here = d.dead_ms < 5000;
				continue;
			}
			d.mind.think(static_cast<int32_t>(dt_ms));
			if (d.hidden) // no collision while waiting (darkling.gd's hide_away)
				park(d.physical);
			else
				move_body(d.physical, d.pos, d.vel, dt_ms, d.gravity, &d.floor, &d.wall);
		}
		for (int i = 0; i < num_darklings_; i++) {
			darkling_body & d = darklings_[i];
			if (!d.here || d.life.dead || d.hidden || !d.mind.attacking())
				continue;
			for (int a = story::BOB; a < story::actors; a++)
				if (alive(a) && touching(d.pos, cast_[a].pos))
					hurt(a);
		}
	}

	// Every soldier's and darkling's body, in the world as it is now made: the hidden and the
	// gone out of the way.
	void embody() {
		world_made_ = world_gen_;
		for (int a = story::BOB; a < story::actors; a++)
			if (cast_[a].here) {
				add_body(cast_[a].physical, cast_[a].pos);
				if (cast_[a].life.dead)
					park(cast_[a].physical);
			}
		for (int i = 0; i < num_darklings_; i++) {
			darkling_body & d = darklings_[i];
			add_body(d.physical, d.pos);
			if (!d.here || d.hidden)
				park(d.physical);
		}
		if (golem_.here) {
			add_body(golem_.physical, golem_.pos);
			if (golem_.life.dead)
				park(golem_.physical);
		}
	}
	void add_body(body & b, const int32_t feet[3]) {
		b.world = *world_;
		b.mover = pmove::player {};
		place_mover(b, feet);
		b.world.add(b.mover);
		b.in = true;
		b.settled = false;
	}
	static void place_mover(body & b, const int32_t feet[3]) {
		for (int i = 0; i < 3; i++)
			b.mover.origin[i] = pmove::F::from_raw(feet[i] + (i == 2 ? body_feet : 0));
	}
	// Out of everyone's way, far under the map: waiting unseen, or gone.
	static void park(body & b) {
		if (!b.in)
			return;
		pmove::player away = b.mover;
		away.origin[2] = pmove::F::from_int(-30000);
		for (pmove::F & v : away.velocity)
			v = pmove::F {};
		b.world.place(away);
		b.settled = false;
	}

	// A frame of a body: pmove's ticks, 50 ms at most each, from feet with vel, wishing across
	// the ground at vel's own speed and way (creature.gd's _steer_toward_velocity), under gravity
	// if it has it (a darkling falling from the sky has none); then feet and vel where pmove left
	// them. floor: it stands on something; wall: what was in its way took half its speed or
	// more. As the game's creatures, it can't push the player, and the player can't push it.
	void move_body(body & b, int32_t feet[3], int32_t vel[3], uint32_t dt_ms, bool falls, bool * floor, bool * wall) {
		using pmove::F;
		if (!b.in)
			return;
		const bool still = !vel[0] && !vel[1] && !vel[2];
		if (still && b.settled && b.mover.origin[0].raw == feet[0] && b.mover.origin[1].raw == feet[1] &&
		    b.mover.origin[2].raw == feet[2] + body_feet && !crowded(feet)) {
			if (floor) // where its last tick left it, as that tick did
				*floor = true;
			if (wall)
				*wall = false;
			return;
		}
		const int32_t was[3] = { feet[0], feet[1], feet[2] };
		place_mover(b, feet);
		for (int i = 0; i < 3; i++)
			b.mover.velocity[i] = F::from_raw(vel[i]);
		const int64_t across = length(vel[0], vel[1]);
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
		if (vel[2] > metre && b.mover.on_ground) {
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
			*wall = across > metre / 10 && 2 * length(vel[0], vel[1]) < across;
	}

	// Whether a body other than the one at feet, or the player, is within 2 m of it across and 3 m
	// up or down: what it stands on or against might move, so a settled body ticks again.
	bool crowded(const int32_t * feet) const {
		auto near = [&](const int32_t * p) {
			if (p == feet)
				return false;
			// In 32 bits: a map is under 2^15 units across.
			auto within = [&](int i, int32_t r) {
				return static_cast<uint32_t>(p[i]) - static_cast<uint32_t>(feet[i]) + static_cast<uint32_t>(r - 1) < static_cast<uint32_t>(2 * r - 1);
			};
			return within(0, 2 * metre) && within(1, 2 * metre) && within(2, 3 * metre);
		};
		if (facts_ && near(facts_->pos[story::PLAYER]))
			return true;
		for (int a = story::BOB; a < story::actors; a++)
			if (cast_[a].here && near(cast_[a].pos))
				return true;
		for (int i = 0; i < num_darklings_; i++)
			if (darklings_[i].here && !darklings_[i].hidden && near(darklings_[i].pos))
				return true;
		return golem_.here && near(golem_.pos);
	}

	bool alive(int a) const {
		if (a == story::PLAYER)
			return facts_ != nullptr;
		return a > story::PLAYER && a < story::actors && cast_[a].here && !cast_[a].life.dead;
	}
	// Where actor a stands: the player's feet, under its origin.
	void feet_of(int a, int32_t out[3]) const {
		if (a == story::PLAYER) {
			memcpy(out, facts_->pos[story::PLAYER], 3 * sizeof(int32_t));
			out[2] -= player_half;
		} else {
			memcpy(out, cast_[a].pos, 3 * sizeof(int32_t));
		}
	}
	bool touching(const int32_t a[3], const int32_t b[3]) const {
		return distance(a, b, true) < touch && a[2] - b[2] < 2 * metre && b[2] - a[2] < 2 * metre;
	}
	// A darkling's blow on actor a: on a soldier, its health brain weighs it (soldier.gd's
	// health is 1, so one lands); the player, whom the game never hurts, carries on.
	void hurt(int a) {
		if (a > story::PLAYER && a < story::actors)
			cast_[a].life.hurt(1000);
	}
	// Whether the line from a to b meets nothing of the level, the map or the ground: a ray at the
	// world's geometry only, the bodies left out, as darkling.gd's (collision mask 1).
	bool clear_line(const int32_t a[3], const int32_t b[3]) const {
		if (!world_)
			return true;
		using pmove::F;
		F fa[3], fb[3];
		for (int i = 0; i < 3; i++) {
			fa[i] = F::from_raw(a[i]);
			fb[i] = F::from_raw(b[i]);
		}
		return world_->level->clear(fa, fb);
	}
	// A number from lo to hi, Q14 (the darklings' randf_range).
	int32_t random_q14(int32_t lo, int32_t hi) {
		seed_ = seed_ * 1103515245u + 12345u;
		return lo + static_cast<int32_t>((seed_ >> 16) % static_cast<uint32_t>(hi - lo + 1));
	}
	static int64_t distance(const int32_t a[3], const int32_t b[3], bool flat) {
		return length(int64_t(a[0]) - b[0], int64_t(a[1]) - b[1], flat ? 0 : int64_t(a[2]) - b[2]);
	}
	// A vector's length, Q16 map units: to a sixteenth of a unit, so its squares fit.
	static int64_t length(int64_t dx, int64_t dy, int64_t dz = 0) {
		return isqrt((dx >> 4) * (dx >> 4) + (dy >> 4) * (dy >> 4) + (dz >> 4) * (dz >> 4)) << 4;
	}
	uint32_t clock_ms_ = 0;
	bool has_ground_ = false;
	ground_trace::field floor_ {};
	int32_t water_ = 0;

	static story::Actor who_of(const char * name) {
		return strcmp(name, "Bob") == 0 ? story::BOB : strcmp(name, "Jeff") == 0 ? story::JEFF
		     : strcmp(name, "Fred") == 0 ? story::FRED : story::nobody;
	}
	// Where the feet are at pos: on the ground, or (without one) on the map's floor under it, where
	// the game's creature falls to from its origin. (Not the origin less a hull's 36 units: the
	// cathedral's darklings and golem stand 16 over their floor, so that sank them 20 units into
	// it, stuck until pmove let them out.)
	int32_t feet_at(const int32_t pos[3]) const {
		if (has_ground_)
			return ground_trace::height(floor_, pos[0], pos[1]);
		int32_t p[3] = { pos[0], pos[1], pos[2] };
		drop(p);
		return p[2];
	}
	// Prop p, one of props_, as the kind of thing it is: a weapon's blow and held sheet, and
	// its pickup brain.
	void arm(prop & p, const char * kind) {
		for (const weapon_kind & w : weapon_kinds)
			if (strcmp(kind, w.kind) == 0) {
				p.weapon = w.kind;
				p.damage = w.damage;
				p.swing_ms = w.swing_ms;
				p.shoots = w.shoots;
				p.held_sheet = sprites::sheet_of(w.held);
			}
		p.world = this;
		p.index = static_cast<int>(&p - props_);
		p.grab.body = &p;
	}

	prop * add_fire(const char * sheet_name, const int32_t at[3]) {
		const int sheet = sprites::sheet_of(sheet_name);
		if (sheet < 0 || num_props_ == max_props)
			return nullptr;
		prop & p = props_[num_props_++];
		p = prop {};
		p.sheet = sheet;
		memcpy(p.pos, at, sizeof p.pos);
		p.burns = true;
		return &p;
	}
	static int32_t mul(int32_t a, int32_t q14) { return static_cast<int32_t>((int64_t(a) * q14) >> 14); }
	static int32_t cos1024(int a) { return sin1024(a + 256); }

	// pos falls until it meets the map's solid, or the ground or the water, a few metres at most.
	void drop(int32_t pos[3]) const {
		int32_t floor = pos[2] - 8 * metre;
		if (has_ground_) {
			const int32_t z = ground_trace::height(floor_, pos[0], pos[1]);
			floor = z > water_ ? z : water_;
		}
		const int32_t step = 1 << 16;
		int32_t p[3] = { pos[0], pos[1], pos[2] };
		while (p[2] - step > floor) {
			p[2] -= step;
			if (renderer::point_leaf(p) == 0) // into the solid: back to the floor's top
				break;
		}
		pos[2] = renderer::point_leaf(p) == 0 ? p[2] + step : p[2] > floor ? p[2] : floor;
	}
	// yaw (Q8) toward target (1024 to a turn) at turn_rate (creature.gd's turn_speed).
	static void turn(int & yaw, int target, int64_t dt_ms) {
		int gap = ((target << 8) - yaw) & 0x3FFFF;
		if (gap >= 0x20000)
			gap -= 0x40000;
		const int64_t k = turn_rate * dt_ms; // of 1000
		yaw += k >= 1000 ? gap : gap * static_cast<int>(k) / 1000;
		yaw &= 0x3FFFF;
	}
	// The square root of v, rounded down: v's top 32 bits' root, then the bits below it one by
	// one, each a 32 x 32 -> 64 multiply (a 64-bit root bit by bit took the GBA's darklings a
	// fifth of their time).
	static int64_t isqrt(int64_t v) {
		if (v <= 0)
			return 0;
		const uint64_t u = static_cast<uint64_t>(v);
		const int bits = 64 - __builtin_clzll(u);
		const int k = bits > 32 ? (bits - 31) / 2 : 0; // u >> 2k fits 32 bits
		uint32_t x = static_cast<uint32_t>(u >> (2 * k)), r = 0;
		for (uint32_t bit = uint32_t(1) << ((31 - __builtin_clz(x)) & ~1); bit; bit >>= 2) {
			if (x >= r + bit) {
				x -= r + bit;
				r = (r >> 1) + bit;
			} else {
				r >>= 1;
			}
		}
		// The root is from r << k to below (r + 1) << k: its low k bits, from the top.
		uint32_t root = r << k;
		for (int b = k - 1; b >= 0; b--) {
			const uint32_t t = root | (uint32_t(1) << b);
			if (uint64_t(t) * t <= u)
				root = t;
		}
		return root;
	}
};

// The darkling's body, as scripts/darkling.gd's functions of the same names.

inline bool prop::give() {
	world->hold(index);
	return true;
}

inline bool darkling_body::has_target() const { return target >= 0 && world->alive(target); }

inline darkling_body::real darkling_body::distance_to_target() const {
	int32_t t[3];
	world->feet_of(target, t);
	return static_cast<real>(troupe::distance(pos, t, true) * 1000 / metre);
}

inline darkling_body::real darkling_body::target_distance_from_spawn() const {
	int32_t t[3];
	world->feet_of(target, t);
	return static_cast<real>(troupe::distance(spawn, t, true) * 1000 / metre);
}

// From half a metre up, to half a metre up the target (darkling.gd's eye height).
inline bool darkling_body::sees_target() const {
	if (!has_target())
		return false;
	int32_t t[3];
	world->feet_of(target, t);
	const int32_t eye[3] = { pos[0], pos[1], pos[2] + metre / 2 };
	t[2] += metre / 2;
	return world->clear_line(eye, t);
}

// Met the ground, a wall or someone: and whoever it met that a blow can hurt (a soldier) is hurt.
inline bool darkling_body::rolled_into_something() {
	bool met = floor || wall;
	for (int a = story::PLAYER; a < story::actors; a++) {
		if (!world->alive(a))
			continue;
		int32_t t[3];
		world->feet_of(a, t);
		if (world->touching(pos, t)) {
			met = true;
			world->hurt(a);
		}
	}
	return met;
}

inline darkling_body::real darkling_body::height_above_spawn() const {
	return static_cast<real>((int64_t(pos[2]) - spawn[2]) * 1000 / metre);
}

inline void darkling_body::drop_dead_target() {
	if (target > story::PLAYER && !world->alive(target))
		target = -1;
}

inline void darkling_body::choose_target() {
	if (named >= 0 && world->alive(named))
		target = named;
	if (target >= 0 && world->alive(target))
		return;
	// The nearest of the player and the soldiers, across the ground.
	target = -1;
	int64_t best = INT64_MAX;
	for (int a = story::PLAYER; a < story::actors; a++) {
		if (!world->alive(a))
			continue;
		int32_t t[3];
		world->feet_of(a, t);
		const int64_t d = troupe::distance(pos, t, true);
		if (d < best) {
			best = d;
			target = static_cast<int8_t>(a);
		}
	}
}

inline void darkling_body::hide_away() {
	vel[0] = vel[1] = vel[2] = 0;
	hidden = true;
}

// Ten metres over its spawn and five off to one side (darkling.gd's SPAWN_OFFSET), no gravity.
inline void darkling_body::fall_from_sky() {
	hidden = false;
	int32_t dx = world->random_q14(-16384, 16384), dy = world->random_q14(-16384, 16384);
	int64_t l = troupe::isqrt(int64_t(dx) * dx + int64_t(dy) * dy);
	if (l == 0) {
		dx = 16384;
		l = 16384;
	}
	pos[0] = spawn[0] + static_cast<int32_t>(int64_t(5 * metre) * dx / l);
	pos[1] = spawn[1] + static_cast<int32_t>(int64_t(5 * metre) * dy / l);
	pos[2] = spawn[2] + 10 * metre;
	gravity = false;
	floor = wall = false;
}

// At the target and downward at least three tenths, at twenty metres a second (ROLL_SPEED).
inline void darkling_body::roll_toward_target() {
	int32_t t[3];
	world->feet_of(target, t);
	int64_t d[3] = { int64_t(t[0]) - pos[0], int64_t(t[1]) - pos[1], int64_t(t[2]) - pos[2] };
	int64_t l = troupe::length(d[0], d[1], d[2]);
	if (l == 0)
		l = 1;
	int64_t u[3] = { d[0] * 16384 / l, d[1] * 16384 / l, d[2] * 16384 / l }; // Q14
	if (u[2] > -4915) { // -0.3
		u[2] = -4915;
		const int64_t m = troupe::isqrt(u[0] * u[0] + u[1] * u[1] + u[2] * u[2]);
		for (int64_t & c : u)
			c = c * 16384 / (m ? m : 1);
	}
	for (int i = 0; i < 3; i++)
		vel[i] = static_cast<int32_t>(u[i] * 20 * metre >> 14);
	if (anim != sprites::roll)
		play(sprites::roll, false);
}

// Gravity back, and a bounce back across the ground at two metres a second.
inline void darkling_body::land() {
	gravity = true;
	const int64_t l = troupe::length(vel[0], vel[1], vel[2]);
	for (int i = 0; i < 2; i++)
		vel[i] = l ? static_cast<int32_t>(-int64_t(vel[i]) * 2 * metre / l) : 0;
	vel[2] = 0;
}

inline void darkling_body::face_target(real dt) {
	if (!has_target())
		return;
	int32_t t[3];
	world->feet_of(target, t);
	const int64_t dx = int64_t(t[0]) - pos[0], dy = int64_t(t[1]) - pos[1];
	if ((dx >> 8) * (dx >> 8) + (dy >> 8) * (dy >> 8) < int64_t(metre >> 8) * (metre >> 8) / 10000) // 0.01 m
		return;
	troupe::turn(yaw, angle_of(dx, dy), dt);
}

// Across the ground at its walk (1.75 m/s, darkling.gd's).
inline void darkling_body::walk_toward_target() {
	int32_t t[3];
	world->feet_of(target, t);
	const int64_t dx = int64_t(t[0]) - pos[0], dy = int64_t(t[1]) - pos[1];
	const int64_t l = troupe::length(dx, dy);
	const int64_t speed = metre * 7 / 4;
	vel[0] = l ? static_cast<int32_t>(dx * speed / l) : 0;
	vel[1] = l ? static_cast<int32_t>(dy * speed / l) : 0;
}

// Up at four metres a second, and at the target at three times its walk.
inline void darkling_body::leap() {
	play(sprites::leap, true);
	if (!has_target())
		return;
	int32_t t[3];
	world->feet_of(target, t);
	const int64_t d[3] = { int64_t(t[0]) - pos[0], int64_t(t[1]) - pos[1], int64_t(t[2]) - pos[2] };
	const int64_t l = troupe::length(d[0], d[1], d[2]);
	const int64_t speed = metre * 21 / 4;
	vel[0] = l ? static_cast<int32_t>(d[0] * speed / l) : 0;
	vel[1] = l ? static_cast<int32_t>(d[1] * speed / l) : 0;
	vel[2] = 4 * metre;
}

inline void darkling_body::hurt_target(real reach) {
	if (!has_target())
		return;
	int32_t t[3];
	world->feet_of(target, t);
	if (troupe::distance(pos, t, false) * 1000 < int64_t(reach) * metre)
		world->hurt(target);
}

// The golem's body, as scripts/golem.gd's functions of the same names.

inline bool golem_body::has_target() const { return target && world->alive(story::PLAYER); }

inline golem_body::real golem_body::distance_to_target() const {
	int32_t t[3];
	world->feet_of(story::PLAYER, t);
	return static_cast<real>(troupe::distance(pos, t, true) * 1000 / metre);
}

inline void golem_body::face_target(real dt) {
	if (!has_target())
		return;
	int32_t t[3];
	world->feet_of(story::PLAYER, t);
	const int64_t dx = int64_t(t[0]) - pos[0], dy = int64_t(t[1]) - pos[1];
	if ((dx >> 8) * (dx >> 8) + (dy >> 8) * (dy >> 8) < int64_t(metre >> 8) * (metre >> 8) / 10000) // 0.01 m
		return;
	troupe::turn(yaw, angle_of(dx, dy), dt);
}

// At its walk, the way to the player in all three directions, then flattened (golem.gd's): slower
// across the ground the steeper the way.
inline void golem_body::walk_toward_target() {
	int32_t t[3];
	world->feet_of(story::PLAYER, t);
	const int64_t d[3] = { int64_t(t[0]) - pos[0], int64_t(t[1]) - pos[1], int64_t(t[2]) - pos[2] };
	const int64_t l = troupe::length(d[0], d[1], d[2]);
	vel[0] = l ? static_cast<int32_t>(d[0] * golem_walk / l) : 0;
	vel[1] = l ? static_cast<int32_t>(d[1] * golem_walk / l) : 0;
}

inline void golem_body::throw_rock() { world->throw_rock(*this); }

} // namespace cast
