// What a map's things do on a native build: the story's soldiers (Bob, Jeff and Fred on the
// island), where the map puts them, the story's commands carried out (walking to its points,
// turning, speaking) and what the story sees of them; and its props, which stand where the map
// puts them (the lifeboat and the weapons fall into place by physics, falling.h, as in the game), and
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

#include "anims.h"
#include "angle.h"
#include "caption.h"
#include "crossbow_gen.h"
#include "darkling_gen.h"
#include "draw_list.h"
#include "falling.h"
#include "floor.h"
#include "golem_gen.h"
#include "health_gen.h"
#include "kind.h"
#include "lines_gen.h"
#include "map.h"
#include "mover.h"
#include "pickup_gen.h"
#include "shots.h"
#include "space.h"
#include "vec.h"
#include "sprites.h"
#include "story.h"
#include "walk_player.h"
#include "weapon_gen.h"

namespace cast {

using mover::body;
using space::cos1024;
using space::distance;
using space::length;
using space::metre;
using space::mul;
using space::sin1024;
using space::way_x;
using space::way_z;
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

struct prop {
	int sheet = -1;
	int32_t pos[3] {}; // Q16 map units: where its origin stands
	int yaw = 0; // 1024 to a turn: its sprite's row 0
	bool shown = true;
	const char * weapon = nullptr; // "Oar", "Sword" or "Crossbow": the player picks it up
	int32_t damage = 0; // a weapon's blow, thousandths (sword.tscn's 2, oar.tscn's 1)
	uint32_t swing_ms = 0; // how long a use lasts
	bool shoots = false; // the crossbow: its blow is a bolt (troupe::fire)
	int held_sheet = -1; // a weapon's, as the player holds it: on the screen
	bool near = false; // the player within its reach, last step
	bool burns = false; // a fire: its frames loop, each fire at its own place in them
	bool swirl = false; // the portal's swirl: shown when the story says
	int8_t body = -1; // troupe::bodies_'s, if physics moves it (a RigidBody3D in the game)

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
// Of them that physics moves: a map's weapons and lifeboat, and the weapon carried in. The island has
// the most, three. Kept few, as the add-in has their room in it.
constexpr int max_falling = 4;

// What the player can pick up and use (scenes/entities/oar.tscn, sword.tscn, crossbow.tscn): the
// blow's harm, and how long a use lasts (the melee swing as before; the crossbow's fire animation).
// And its sheet as the player holds it (render_sprites.gd's held weapons, drawn on the screen).
struct weapon_kind {
	const char * kind;
	int32_t damage; // a blow's, thousandths; a shooter's is its shot's own (crossbow_brain.gd)
	uint32_t swing_ms;
	bool shoots;
	const char * held;
};
constexpr weapon_kind weapon_kinds[] = {
	{ "Oar", 1000, 500, false, "Heldoar" },
	{ "Sword", 2000, 500, false, "Heldsword" },
	{ "Crossbow", 0, 483, true, "Heldbow" },
};

// A crossbow bolt (scripts/bolt.gd's body here), or a rock the golem throws (golem.gd's): straight,
// with no gravity, until it meets the level or a body, or five seconds pass; then its burst (a
// bolt's) or puff of smoke (a rock's) shows a while. What a bolt does is its brain's
// (scripts/brains/crossbow_brain.gd); whom it can hurt, a number each, are the darklings, then the
// soldiers, then the golem (troupe::target).
struct bolt : shots::shot {
	using real = int32_t; // the brain's: thousandths
	bool rock = false; // the golem's: it hurts nobody here (the game's player has no health)
	bool golem_struck = false; // it met the golem's height, taller than its body (troupe::step_bolts)
	troupe * world = nullptr;
	crossbow::brain<bolt, space::vec> mind; // a bolt's

	void launch(const space::vec & from, const space::vec & velocity) {
		from.onto(pos);
		velocity.onto(vel);
	}
	int32_t targets() const;
	bool target_here(int32_t i) const;
	space::vec target_at(int32_t i) const;
	bool struck(int32_t i) const;
	void hurt(int32_t i, real damage);
	void vanish() { flying = false; }
	void explode(const space::vec &) {} // shots.h shows its burst
};
constexpr int max_bolts = 8;
constexpr int32_t rock_speed = 25 * metre; // golem.gd's 25 m/s
constexpr uint32_t rock_life_ms = 5000, burst_ms = 400, smoke_ms = 750;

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
	anims::anim anim = anims::idle;
	int32_t vel[3] {}; // Q16 map units a second
	body physical;

	// The health brain's body (scripts/creature.gd's and soldier.gd's): a darkling's blow, and
	// it falls (life.dead), and lies there till it's gone, soldier_gone_ms on, as in Godot.
	uint32_t dead_ms = 0; // since it fell
	void hit() {}
	void die() {
		speak_ms = 0;
		anim = anims::die;
		anim_ms = dead_ms = 0;
	}
	health::brain<soldier> life;
};

// How long each animation a darkling plays once lasts, ms (its model's, darkling.glb).
inline uint32_t darkling_once_ms(anims::anim a) {
	return a == anims::stand ? 580 : a == anims::attack ? 725 : a == anims::leap || a == anims::die ? 967 : 0;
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
	anims::anim anim = anims::idle;
	uint32_t anim_ms = 0;
	bool once = false; // anim plays once
	darkling::brain<darkling_body> mind;
	health::brain<darkling_body> life;

	// The health brain's body (scripts/creature.gd's): hurt, it turns on the player, whose blows
	// alone reach it here; dead (life.dead), it falls, and is gone five seconds on.
	void hit() { target = story::PLAYER; }
	void die() {
		vel[0] = vel[1] = vel[2] = 0;
		play(anims::die, true);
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
		if (anim != anims::stand)
			play(anims::stand, true);
	}
	void stop() { vel[0] = vel[2] = 0; }
	void face_target(real dt);
	void walk_toward_target();
	void animate(int32_t a) { // darkling::Anim
		const anims::anim want = a == darkling::WALKING ? anims::run : anims::idle;
		if (anim != want || once)
			play(want, false);
	}
	void strike() { play(anims::attack, true); }
	void leap();
	void hurt_target(real reach);

	void play(anims::anim a, bool play_once) {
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
inline uint32_t golem_once_ms(anims::anim a) { return a == anims::roar ? 2900 : a == anims::attack || a == anims::die ? 967 : 0; }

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
	anims::anim anim = anims::idle;
	uint32_t anim_ms = 0;
	bool once = false; // anim plays once
	golem::brain<golem_body> mind;
	health::brain<golem_body> life;

	// The health brain's body (scripts/golem.gd's): hurt, it turns on the player; dead, it falls
	// and stays where it fell.
	void hit() { target = true; }
	void die() {
		vel[0] = vel[1] = vel[2] = 0;
		play(anims::die, true);
		mind.fall();
	}

	bool has_target() const;
	real distance_to_target() const;
	bool animation_over() const { return once && anim_ms >= golem_once_ms(anim); }

	void target_player() { target = true; }
	void stop() { vel[0] = vel[2] = 0; }
	void face_target(real dt);
	void walk_toward_target();
	void animate(int32_t a) { // golem::Anim, looped
		const anims::anim want = a == golem::WALKING ? anims::run : anims::idle;
		if (anim != want || once)
			play(want, false);
	}
	void play_once(int32_t a) { play(a == golem::ROARING ? anims::roar : anims::attack, true); }
	uint32_t speak_ms = 0; // its "ROAR!" captioned this much longer, as a soldier's line
	void roar() { speak_ms = golem_once_ms(anims::roar); }
	void throw_rock();

	void play(anims::anim a, bool play_once) {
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
		num_falling_ = 0;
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
		floor_.enter(blob);
		int n;
		const map::entity * entities = map::entities(blob, n);
		for (int i = 0; i < n; i++) {
			const map::entity & e = entities[i];
			const kind what(e);
			const int yaw = (e.yaw - model_facing) & 1023;
			if (what.is("Soldier")) {
				const char * name = e.get("targetname");
				const story::Actor who = who_of(name);
				if (who == story::nobody)
					continue;
				soldier & s = cast_[who];
				s.here = true;
				s.life.body = &s;
				s.life.health = 1000; // soldier.gd's 1
				s.sheet = sprites::sheet_of(name);
				memcpy(s.pos, e.pos, sizeof s.pos);
				s.pos[1] = floor_.feet_at(s.pos);
				s.yaw = yaw << 8;
			} else if (what.is("Darkling")) {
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
				memcpy(d.pos, e.pos, sizeof d.pos);
				d.pos[1] = floor_.feet_at(d.pos);
				memcpy(d.spawn, d.pos, sizeof d.spawn);
				d.yaw = yaw << 8;
				const char * target = e.get("target", "Player");
				d.named = static_cast<int8_t>(strcmp(target, "Player") == 0 ? story::PLAYER : who_of(target));
				d.mind.start(e.number("body") == 1); // only body 1 falls from the sky (darkling.gd's setup)
			} else if (what.is("Golem")) {
				golem_body & g = golem_;
				g.world = this;
				g.mind.body = &g;
				g.life.body = &g;
				g.life.health = 40000; // golem.gd's 40
				g.here = true;
				g.sheet = sprites::sheet_of("Golem");
				memcpy(g.pos, e.pos, sizeof g.pos);
				g.pos[1] = floor_.feet_at(g.pos);
				g.yaw = yaw << 8;
			} else if (what.is("Effect")) {
				// A tall torch's fire or a campfire; a wall torch's comes with the torch. The
				// portal's swirl (type 3) hangs over it (portal_sprite.gd's 1.8 m), hidden till the
				// story shows it; where the effect is, is the story's portal point.
				static const char * const fires[] = { nullptr, "Tallfire", "Campfire" };
				const int32_t type = e.number("type");
				if (type >= 1 && type <= 2)
					add_fire(fires[type], e.pos);
				if (type == 3) {
					memcpy(swirl_, e.pos, sizeof swirl_);
					has_swirl_ = true;
					const int32_t at[3] = { e.pos[0], e.pos[1] + swirl_up, e.pos[2] };
					if (prop * p = add_fire("Swirl", at)) {
						p->swirl = true;
						p->shown = false;
					}
				}
			} else if (what.word()[0] && num_props_ < max_props) {
				prop & p = props_[num_props_];
				p = prop {};
				p.sheet = sprites::sheet_of(what.word());
				if (p.sheet < 0)
					continue;
				num_props_++;
				memcpy(p.pos, e.pos, sizeof p.pos);
				p.yaw = yaw;
				arm(p, what.word());
				if (what.is("Torch")) {
					const int32_t at[3] = { p.pos[0] + mul(torch_fire_out, way_x(yaw)), p.pos[1] + torch_fire_up,
					                        p.pos[2] + mul(torch_fire_out, way_z(yaw)) };
					add_fire("Torchfire", at);
				}
				// What physics moves starts half a metre up and drops into place (level_loader.gd's
				// _spawn), but the crossbow, which is frozen (crossbow.tscn) till it has been held.
				if (what.is("Lifeboat"))
					let_fall(p, falling::half, 3); // its keel at its origin; lifeboat.tscn's linear_damp
				if (p.body >= 0 && !what.is("Crossbow")) {
					p.pos[1] += metre / 2;
					bodies_[p.body].put(p.pos, {});
				}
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
		for (int i = 0; i < num_props_; i++)
			if (props_[i].body >= 0)
				mix3(props_[i].pos), mix(props_[i].shown);
		mix(held_), mix(swing_ms_), mix(dice_.seed), mix(clock_ms_);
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
			const int32_t chest[3] = { feet[0], feet[1] + up, feet[2] };
			const int64_t dx = (int64_t(chest[0]) - eye[0]) >> 8, dz = (int64_t(chest[2]) - eye[2]) >> 8;
			if (dx * dx + dz * dz >= best || !sees(eye, chest))
				return;
			best = dx * dx + dz * dz;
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
		int32_t met[3] = { at[0], at[1], at[2] };
		if (!mover::probe(*world_, eye, met))
			return true;
		const int64_t dx = (int64_t(met[0]) - at[0]) >> 16, dz = (int64_t(met[2]) - at[2]) >> 16;
		return dx * dx + dz * dz < 40 * 40; // on the foe's own body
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

	// Which way the player looks across the ground (1024 to a turn): the way they throw what they
	// drop.
	void face(int yaw) { player_yaw_ = yaw; }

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
		step_falling(dt_ms);
		pick_up();
		step_darklings(dt_ms);
		step_golem(dt_ms);
		step_bolts(dt_ms);
		for (int a = story::BOB; a < story::actors; a++) {
			soldier & s = cast_[a];
			s.life.think(static_cast<int32_t>(dt_ms));
			if (s.here && s.life.dead) { // falling, then lying there
				mover::park(s.physical);
				s.anim_ms += dt_ms;
				s.dead_ms = s.dead_ms < soldier_gone_ms ? s.dead_ms + dt_ms : soldier_gone_ms;
			}
			if (!s.here || s.life.dead)
				continue;
			s.speak_ms = s.speak_ms > dt_ms ? s.speak_ms - dt_ms : 0;
			const anims::anim was = s.anim;
			int32_t speed = 0;
			const int32_t * to = nullptr; // what to turn toward
			s.vel[0] = s.vel[2] = 0;
			if (s.going != story::no_point && f.has[s.going]) {
				const int32_t * p = f.at[s.going];
				const int64_t dx = int64_t(p[0]) - s.pos[0], dz = int64_t(p[2]) - s.pos[2];
				const int64_t d = space::isqrt(dx * dx + dz * dz);
				if (d < arrive) {
					s.going = story::no_point;
				} else { // soldier.gd's: at its walk or run straight at the point
					speed = d > 2 * arrive ? run_speed : walk_speed;
					s.vel[0] = static_cast<int32_t>(dx * speed / d);
					s.vel[2] = static_cast<int32_t>(dz * speed / d);
					to = p;
				}
			}
			move_body(s.physical, s.pos, s.vel, dt_ms, true, nullptr, nullptr);
			if (!to && s.facing != story::nobody && f.present[s.facing])
				to = f.pos[s.facing];
			if (to)
				space::turn(s.yaw, yaw_of(int64_t(to[0]) - s.pos[0], int64_t(to[2]) - s.pos[2]), turn_rate, dt_ms);
			s.anim = speed ? anims::run : s.speak_ms ? anims::talk : anims::idle;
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

	// The soldiers', darklings', golem's and props' sprites as seen from eye, the farthest first,
	// then the bolts' and rocks' spots, and last what the player holds, on the screen (held,
	// swinging through its attack while a use lasts), into out (room for max_visible): what the
	// platform draws with the frame (platform.h's sprites_ahead). Returns how many.
	//
	// a (Q16): how far the frame is from the tick before to the last, each body drawn that far
	// between where it was and where it is.
	int visible(const int32_t eye[3], int32_t a, sprites::item * out) const {
		sprites::draw_list<max_bodies> list(eye);
		for (int a = story::BOB; a < story::actors; a++) {
			const soldier & s = cast_[a];
			if (!s.here || s.sheet < 0 || (s.life.dead && s.dead_ms >= soldier_gone_ms))
				continue;
			int32_t pos[3];
			space::between(s.was, s.pos, a, pos);
			if (!s.life.dead) {
				list.add(s.sheet, [&] { return sprites::column_of(s.sheet, s.anim, s.anim_ms); }, s.yaw >> 8, pos);
				continue;
			}
			// Fallen: forward along his +Z, which faces his yaw less a quarter turn (model_facing).
			const int z_yaw = ((s.yaw >> 8) - model_facing) & 1023;
			const int32_t at[3] = { pos[0] + mul(soldier_fall_forward, way_x(z_yaw)), pos[1],
				                    pos[2] + mul(soldier_fall_forward, way_z(z_yaw)) };
			list.add(s.sheet, [&] { return sprites::column_of(s.sheet, s.anim, s.anim_ms, true); }, s.yaw >> 8, at);
		}
		for (int i = 0; i < num_darklings_; i++) {
			const darkling_body & d = darklings_[i];
			if (d.here && !d.hidden && d.sheet >= 0) {
				int32_t pos[3];
				space::between(d.was, d.pos, a, pos);
				list.add(d.sheet, [&] { return d.column(); }, d.yaw >> 8, pos);
			}
		}
		if (golem_.here && golem_.sheet >= 0) {
			int32_t pos[3];
			space::between(golem_.was, golem_.pos, a, pos);
			list.add(golem_.sheet, [&] { return golem_.column(); }, golem_.yaw >> 8, pos);
		}
		for (int i = 0; i < num_props_; i++) {
			const auto & p = props_[i];
			if (!p.shown)
				continue;
			int32_t pos[3];
			memcpy(pos, p.pos, sizeof pos);
			if (p.body >= 0)
				space::between(bodies_[p.body].was, p.pos, a, pos);
			// each fire 211 ms on from the one before, so they don't flicker as one
			list.add(p.sheet, [&] { return p.burns ? sprites::column_of(p.sheet, anims::idle, clock_ms_ + 211 * i) : 0; }, p.yaw, pos);
		}
		int n = list.onto(out);
		// The bolts over them, small enough not to need sorting: a pale tip and a wooden shaft a
		// tenth of a metre a spot behind it; a burst grows and fades (the game's CrossbowExplode).
		auto spot = [&](const int32_t * pos, int32_t radius, uint16_t colour, bool glow = false, int level = 256) {
			out[n++] = sprites::spot_item(pos, radius, colour, glow, level);
		};
		for (const bolt & bt : bolts_) {
			if (!bt.flying && !bt.burst)
				continue;
			shots::shot b = bt;
			space::between(bt.was, bt.pos, a, b.pos);
			if (bt.rock && b.flying) {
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
				const int32_t top[3] = { b.pos[0], b.pos[1] + metre * 2 / 25, b.pos[2] };
				spot(top, metre * 3 / 20, 0xDE98);
			} else if (bt.rock) { // its puff of smoke (the game's SmokeBallHL), growing and fading
				const int32_t grown = static_cast<int32_t>(b.age_ms * 256 / smoke_ms);
				spot(b.pos, metre * 2 / 5 + mul(metre * 4 / 5, grown << 6), 0x4208, true, 256 - grown);
			} else if (b.flying) {
				spot(b.pos, metre / 25, 0xCE5A);
				for (int k = 1; k <= 3; k++) {
					const int32_t at[3] = { b.pos[0] - b.vel[0] / 250 * k, b.pos[1] - b.vel[1] / 250 * k, b.pos[2] - b.vel[2] / 250 * k };
					spot(at, metre / 33, 0x6A86);
				}
			} else {
				const int32_t grown = static_cast<int32_t>(b.age_ms * 256 / burst_ms);
				spot(b.pos, metre * 3 / 10 + mul(metre / 2, grown << 6), 0x8242, true, 256 - grown);
			}
		}
		if (held_ >= 0 && props_[held_].held_sheet >= 0) {
			const prop & p = props_[held_];
			sprites::item & o = out[n++];
			o = sprites::item {};
			o.sheet = static_cast<int16_t>(p.held_sheet);
			o.column = static_cast<int16_t>(swing_ms_ ? sprites::column_through(p.held_sheet, anims::attack, p.swing_ms - swing_ms_, p.swing_ms)
			                                          : sprites::column_of(p.held_sheet, anims::idle, 0));
		}
		return n;
	}

	// While someone speaks: "BOB: " and the line, wrapped into rows, at most rows_max of them and never
	// more than two, which leaves the view to see by, paged through as the recording plays. Returns how
	// many rows; 0 when nobody speaks.
	static constexpr int caption_rows = 2;
	static_assert(caption_rows <= caption::max_rows);
	int caption(caption::rows & out, int rows_max) const {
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
			const uint32_t whole = line_ms(static_cast<story::Actor>(a), s.line);
			return caption::page(said, rows_max, whole > s.speak_ms ? whole - s.speak_ms : 0, whole, out);
		}
		return 0;
	}

	const soldier & operator[](story::Actor a) const { return cast_[a]; }

private:
	friend struct darkling_body;
	friend struct golem_body;
	friend struct bolt;
	soldier cast_[story::actors];
	prop props_[max_props];
	int num_props_ = 0;
	falling::body bodies_[max_falling]; // the props' that physics moves
	int num_falling_ = 0;
	int player_yaw_ = 0; // face()'s
	darkling_body darklings_[max_darklings];
	int num_darklings_ = 0;
	golem_body golem_;
	int32_t swirl_[3] {}; // the portal's swirl (wanderyn_effect type 3): the story's portal point
	bool has_swirl_ = false;
	const story::facts<int32_t> * facts_ = nullptr; // this step's: where the player is
	int held_ = -1; // the prop the player holds
	uint32_t swing_ms_ = 0;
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
	space::dice dice_; // the darklings'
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
			                  o[1] - player_half - p.pos[1] < 2 * metre && p.pos[1] - o[1] < 2 * metre;
			if (near && !p.near) // coming into its reach (item.gd's body_entered)
				p.grab.touched();
			p.near = near;
		}
	}

	// The player holds prop i (prop::give, the pickup brain's), throwing what they held forward
	// from where it was held (player.gd's drop_item), within its reach already.
	void hold(int i) {
		if (held_ >= 0) {
			prop & was = props_[held_];
			was.shown = true;
			was.near = true;
			was.grab.dropped();
			// As player.gd holds it: 0.3 m to the right of the eye, 0.3 m under it and 0.5 m ahead,
			// or as far that way as there is room.
			const int32_t fx = way_x(player_yaw_), fz = way_z(player_yaw_); // its right: (-fz, fx)
			const int32_t * o = facts_->pos[story::PLAYER];
			const int32_t eye[3] = { o[0], o[1] + (pmove::eye_above_origin << 16), o[2] };
			was.pos[0] = eye[0] + mul(metre / 2, fx) - mul(metre * 3 / 10, fz);
			was.pos[1] = eye[1] - metre * 3 / 10;
			was.pos[2] = eye[2] + mul(metre / 2, fz) + mul(metre * 3 / 10, fx);
			if (world_)
				mover::probe_level(*world_, eye, was.pos);
			was.yaw = player_yaw_;
			using falling::F;
			const F speed = F::from_int(5);
			if (was.body >= 0) // way_x and way_z are Q14
				bodies_[was.body].put(was.pos, { speed * F::from_raw(fx * 4), F {}, speed * F::from_raw(fz * 4) });
		}
		held_ = i;
		if (props_[i].body >= 0)
			bodies_[props_[i].body].hold();
	}

	// What physics moves of the props, a tick on. In water it floats where it went in: the game's
	// shore keeps it out (shore.gd), and here it must not sink out of reach.
	void step_falling(uint32_t dt_ms) {
		for (int i = 0; i < num_props_; i++) {
			prop & p = props_[i];
			if (p.body < 0)
				continue;
			falling::body & b = bodies_[p.body];
			memcpy(b.was, p.pos, sizeof b.was);
			if (!b.awake || !world_)
				continue;
			b.step(dt_ms, world_->level, p.pos);
			if (b.in_water(*world_->level)) {
				memcpy(p.pos, b.was, sizeof p.pos);
				floor_.drop(p.pos); // to the water's top
				b.hold();
			}
		}
	}

	// The blow of what the player holds (scripts/weapon.gd's _do_attack): every darkling within
	// reach of their chest is hurt.
	void strike() {
		const int32_t damage = props_[held_].damage;
		int32_t chest[3];
		memcpy(chest, facts_->pos[story::PLAYER], sizeof chest);
		chest[1] += player_chest_up;
		for (int i = 0; i < num_darklings_; i++) {
			darkling_body & d = darklings_[i];
			if (!d.here || d.hidden || d.life.dead)
				continue;
			const int32_t centre[3] = { d.pos[0], d.pos[1] + metre * 3 / 4, d.pos[2] };
			if (distance(chest, centre, false) < weapon_reach)
				d.life.hurt(damage);
		}
		const int32_t centre[3] = { golem_.pos[0], golem_.pos[1] + metre * 3 / 4, golem_.pos[2] };
		if (golem_.here && distance(chest, centre, false) < weapon_reach)
			hurt_golem(damage);
	}

	// The crossbow's shot: a bolt from the eye, along the look.
	void fire() {
		const int32_t across = cos1024(aim_pitch_);
		bolt & b = shots::free_of(bolts_);
		b.world = this;
		b.mind.body = &b;
		b.mind.fire(space::vec::of(aim_eye_), { mul(metre, mul(across, way_x(aim_yaw_))), mul(metre, sin1024(aim_pitch_)),
		                                        mul(metre, mul(across, way_z(aim_yaw_))) });
	}

	// The golem's throw (golem.gd's _spawn_rock): a rock from its hand (2.5 m up, a metre behind
	// it and half a metre to its right, as the game has it) at 25 m/s, aimed from 2.5 m up its
	// middle at half a metre up the player.
	void throw_rock(const golem_body & g) {
		if (!facts_)
			return;
		const int y = g.yaw >> 8;
		const int32_t fx = way_x(y), fz = way_z(y); // Q14: the way it faces
		int32_t at[3];
		feet_of(story::PLAYER, at);
		at[1] += metre / 2;
		const int64_t d[3] = { int64_t(at[0]) - g.pos[0], int64_t(at[1]) - (g.pos[1] + metre * 5 / 2),
			                   int64_t(at[2]) - g.pos[2] };
		const int64_t l = length(d[0], d[1], d[2]);
		if (!l)
			return;
		bolt & b = shots::free_of(bolts_);
		b.rock = true;
		b.pos[0] = g.pos[0] - mul(metre, fx) - mul(metre / 2, fz);
		b.pos[1] = g.pos[1] + metre * 5 / 2;
		b.pos[2] = g.pos[2] - mul(metre, fz) + mul(metre / 2, fx);
		for (int i = 0; i < 3; i++)
			b.vel[i] = static_cast<int32_t>(d[i] * rock_speed / l);
	}

	// Each bolt or rock flies on, stopped by the first thing it meets, the level or a body: a
	// bolt's trace leaves the player out (the player's world), a rock's the golem (its own); and a
	// bolt meets the golem's whole height, taller than its body's box.
	void step_bolts(uint32_t dt_ms) {
		for (bolt & b : bolts_) {
			auto meets_golem = [&](const int32_t from[3], int32_t to[3]) {
				if (b.rock || !golem_.here || golem_.life.dead)
					return false;
				constexpr int32_t slack = 2 << 16; // a little wider than its body, which may have stopped the trace
				const int32_t lo[3] = { golem_.pos[0] - golem_half - slack, golem_.pos[1] - slack, golem_.pos[2] - golem_half - slack };
				const int32_t hi[3] = { golem_.pos[0] + golem_half + slack, golem_.pos[1] + golem_height + slack,
					                    golem_.pos[2] + golem_half + slack };
				return b.golem_struck = space::segment_box(from, to, lo, hi, to);
			};
			walk_player::player_world * const through = !b.rock ? world_ : golem_.physical.in ? &golem_.physical.world : nullptr;
			// A bolt's life is its brain's.
			const bool met = shots::step(b, dt_ms, b.rock ? rock_life_ms : UINT32_MAX, b.rock ? smoke_ms : burst_ms, through, meets_golem);
			if (b.rock)
				continue;
			if (met)
				b.mind.met(space::vec::of(b.pos));
			else if (b.flying)
				b.mind.think(static_cast<int32_t>(dt_ms));
		}
	}

	// Whom a bolt can hurt (bolt::targets), target i: a darkling, a soldier or, neither, the golem,
	// whose roar may turn a blow. Its feet, and whether it's there to be hurt.
	struct bolt_target {
		darkling_body * d;
		soldier * s;
		const int32_t * feet;
		bool here;
	};
	static constexpr int num_soldiers = story::actors - story::BOB;
	bolt_target target(int i) {
		if (i < num_darklings_) {
			darkling_body & d = darklings_[i];
			return { &d, nullptr, d.pos, d.here && !d.hidden && !d.life.dead };
		}
		i -= num_darklings_;
		if (i < num_soldiers) {
			soldier & s = cast_[story::BOB + i];
			return { nullptr, &s, s.pos, s.here && !s.life.dead };
		}
		return { nullptr, nullptr, golem_.pos, golem_.here && !golem_.life.dead };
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
			mover::park(g.physical);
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
				mover::park(d.physical);
				d.dead_ms += dt_ms;
				d.here = d.dead_ms < 5000;
				continue;
			}
			d.mind.think(static_cast<int32_t>(dt_ms));
			if (d.hidden) // no collision while waiting (darkling.gd's hide_away)
				mover::park(d.physical);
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
				mover::add(cast_[a].physical, *world_, cast_[a].pos);
				if (cast_[a].life.dead)
					mover::park(cast_[a].physical);
			}
		for (int i = 0; i < num_darklings_; i++) {
			darkling_body & d = darklings_[i];
			mover::add(d.physical, *world_, d.pos);
			if (!d.here || d.hidden)
				mover::park(d.physical);
		}
		if (golem_.here) {
			mover::add(golem_.physical, *world_, golem_.pos);
			if (golem_.life.dead)
				mover::park(golem_.physical);
		}
	}
	// A tick of a body (mover.h): the others it could stand on or against are the cast and the player.
	void move_body(body & b, int32_t feet[3], int32_t vel[3], uint32_t dt_ms, bool falls, bool * floor, bool * wall) {
		mover::move(b, feet, vel, dt_ms, falls, floor, wall, [&] { return crowded(feet); });
	}
	// Whether a body other than the one at feet, or the player, is near it.
	bool crowded(const int32_t * feet) const {
		auto near = [&](const int32_t * p) { return p != feet && mover::near(p, feet); };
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
			out[1] -= player_half;
		} else {
			memcpy(out, cast_[a].pos, 3 * sizeof(int32_t));
		}
	}
	bool touching(const int32_t a[3], const int32_t b[3]) const {
		return distance(a, b, true) < touch && a[1] - b[1] < 2 * metre && b[1] - a[1] < 2 * metre;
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
		return mover::clear_line(*world_, a, b);
	}
	uint32_t clock_ms_ = 0;
	space::floor_finder floor_;

	static story::Actor who_of(const char * name) {
		return strcmp(name, "Bob") == 0 ? story::BOB : strcmp(name, "Jeff") == 0 ? story::JEFF
		     : strcmp(name, "Fred") == 0 ? story::FRED : story::nobody;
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
		if (p.weapon)
			let_fall(p, 0, 2); // its box about its origin; item.gd's linear_damp
	}
	// Physics moves p from now on, once it is put somewhere (falling::body's make).
	void let_fall(prop & p, int32_t up, int damp) {
		if (num_falling_ == max_falling)
			return;
		p.body = static_cast<int8_t>(num_falling_);
		bodies_[num_falling_++].make(up, damp);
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
	return space::thousandths(distance(pos, t, true));
}

inline darkling_body::real darkling_body::target_distance_from_spawn() const {
	int32_t t[3];
	world->feet_of(target, t);
	return space::thousandths(distance(spawn, t, true));
}

// From half a metre up, to half a metre up the target (darkling.gd's eye height).
inline bool darkling_body::sees_target() const {
	if (!has_target())
		return false;
	int32_t t[3];
	world->feet_of(target, t);
	const int32_t eye[3] = { pos[0], pos[1] + metre / 2, pos[2] };
	t[1] += metre / 2;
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
	return static_cast<real>((int64_t(pos[1]) - spawn[1]) * 1000 / metre);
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
		const int64_t d = distance(pos, t, true);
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
	int32_t dx = -world->dice_.roll(-16384, 16384), dz = world->dice_.roll(-16384, 16384);
	int64_t l = space::isqrt(int64_t(dx) * dx + int64_t(dz) * dz);
	if (l == 0) {
		dx = 16384;
		l = 16384;
	}
	pos[0] = spawn[0] + static_cast<int32_t>(int64_t(5 * metre) * dx / l);
	pos[1] = spawn[1] + 10 * metre;
	pos[2] = spawn[2] + static_cast<int32_t>(int64_t(5 * metre) * dz / l);
	gravity = false;
	floor = wall = false;
}

// At the target and downward at least three tenths, at twenty metres a second (ROLL_SPEED).
inline void darkling_body::roll_toward_target() {
	int32_t t[3];
	world->feet_of(target, t);
	int64_t d[3] = { int64_t(t[0]) - pos[0], int64_t(t[1]) - pos[1], int64_t(t[2]) - pos[2] };
	int64_t l = length(d[0], d[1], d[2]);
	if (l == 0)
		l = 1;
	int64_t u[3] = { d[0] * 16384 / l, d[1] * 16384 / l, d[2] * 16384 / l }; // Q14
	if (u[1] > -4915) { // -0.3
		u[1] = -4915;
		const int64_t m = space::isqrt(u[0] * u[0] + u[1] * u[1] + u[2] * u[2]);
		for (int64_t & c : u)
			c = c * 16384 / (m ? m : 1);
	}
	for (int i = 0; i < 3; i++)
		vel[i] = static_cast<int32_t>(u[i] * 20 * metre >> 14);
	if (anim != anims::roll)
		play(anims::roll, false);
}

// Gravity back, and a bounce back across the ground at two metres a second.
inline void darkling_body::land() {
	gravity = true;
	const int64_t l = length(vel[0], vel[1], vel[2]);
	for (int i = 0; i < 3; i += 2)
		vel[i] = l ? static_cast<int32_t>(-int64_t(vel[i]) * 2 * metre / l) : 0;
	vel[1] = 0;
}

inline void darkling_body::face_target(real dt) {
	if (!has_target())
		return;
	int32_t t[3];
	world->feet_of(target, t);
	const int64_t dx = int64_t(t[0]) - pos[0], dz = int64_t(t[2]) - pos[2];
	if ((dx >> 8) * (dx >> 8) + (dz >> 8) * (dz >> 8) < int64_t(metre >> 8) * (metre >> 8) / 10000) // 0.01 m
		return;
	space::turn(yaw, yaw_of(dx, dz), turn_rate, dt);
}

// Across the ground at its walk (1.75 m/s, darkling.gd's).
inline void darkling_body::walk_toward_target() {
	int32_t t[3];
	world->feet_of(target, t);
	const int64_t dx = int64_t(t[0]) - pos[0], dz = int64_t(t[2]) - pos[2];
	const int64_t l = length(dx, dz);
	const int64_t speed = metre * 7 / 4;
	vel[0] = l ? static_cast<int32_t>(dx * speed / l) : 0;
	vel[2] = l ? static_cast<int32_t>(dz * speed / l) : 0;
}

// Up at four metres a second, and at the target at three times its walk.
inline void darkling_body::leap() {
	play(anims::leap, true);
	if (!has_target())
		return;
	int32_t t[3];
	world->feet_of(target, t);
	const int64_t d[3] = { int64_t(t[0]) - pos[0], int64_t(t[1]) - pos[1], int64_t(t[2]) - pos[2] };
	const int64_t l = length(d[0], d[1], d[2]);
	const int64_t speed = metre * 21 / 4;
	vel[0] = l ? static_cast<int32_t>(d[0] * speed / l) : 0;
	vel[1] = 4 * metre;
	vel[2] = l ? static_cast<int32_t>(d[2] * speed / l) : 0;
}

inline void darkling_body::hurt_target(real reach) {
	if (!has_target())
		return;
	int32_t t[3];
	world->feet_of(target, t);
	if (distance(pos, t, false) * 1000 < int64_t(reach) * metre)
		world->hurt(target);
}

// A bolt's body, as scripts/bolt.gd's functions of the same names.

inline int32_t bolt::targets() const { return world->num_darklings_ + troupe::num_soldiers + 1; }

inline bool bolt::target_here(int32_t i) const { return world->target(i).here; }

inline space::vec bolt::target_at(int32_t i) const { return space::vec::of(world->target(i).feet); }

// Each body is a box over its feet (mover.h's), so the one whose box the bolt stopped at is the
// one it struck; the golem, struck when the bolt met its height.
inline bool bolt::struck(int32_t i) const {
	const troupe::bolt_target t = world->target(i);
	if (!t.d && !t.s)
		return golem_struck;
	constexpr int32_t half = 16 << 16, height = 72 << 16, slack = 2 << 16; // hull 1's box
	return pos[0] - t.feet[0] < half + slack && t.feet[0] - pos[0] < half + slack && pos[2] - t.feet[2] < half + slack &&
	       t.feet[2] - pos[2] < half + slack && pos[1] > t.feet[1] - slack && pos[1] < t.feet[1] + height + slack;
}

inline void bolt::hurt(int32_t i, real damage) {
	const troupe::bolt_target t = world->target(i);
	if (t.d)
		t.d->life.hurt(damage);
	else if (t.s)
		t.s->life.hurt(damage);
	else
		world->hurt_golem(damage);
}

// The golem's body, as scripts/golem.gd's functions of the same names.

inline bool golem_body::has_target() const { return target && world->alive(story::PLAYER); }

inline golem_body::real golem_body::distance_to_target() const {
	int32_t t[3];
	world->feet_of(story::PLAYER, t);
	return space::thousandths(distance(pos, t, true));
}

inline void golem_body::face_target(real dt) {
	if (!has_target())
		return;
	int32_t t[3];
	world->feet_of(story::PLAYER, t);
	const int64_t dx = int64_t(t[0]) - pos[0], dz = int64_t(t[2]) - pos[2];
	if ((dx >> 8) * (dx >> 8) + (dz >> 8) * (dz >> 8) < int64_t(metre >> 8) * (metre >> 8) / 10000) // 0.01 m
		return;
	space::turn(yaw, yaw_of(dx, dz), turn_rate, dt);
}

// At its walk, the way to the player in all three directions, then flattened (golem.gd's): slower
// across the ground the steeper the way.
inline void golem_body::walk_toward_target() {
	int32_t t[3];
	world->feet_of(story::PLAYER, t);
	const int64_t d[3] = { int64_t(t[0]) - pos[0], int64_t(t[1]) - pos[1], int64_t(t[2]) - pos[2] };
	const int64_t l = length(d[0], d[1], d[2]);
	vel[0] = l ? static_cast<int32_t>(d[0] * golem_walk / l) : 0;
	vel[2] = l ? static_cast<int32_t>(d[2] * golem_walk / l) : 0;
}

inline void golem_body::throw_rock() { world->throw_rock(*this); }

} // namespace cast
