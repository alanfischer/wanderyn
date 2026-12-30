// What a map's things do on a native build: the story's soldiers (Bob, Jeff and Fred on the
// island), where the map puts them, the story's commands carried out (walking to its points,
// turning, speaking) and what the story sees of them; and its props, which stand where the map
// puts them (the lifeboat and the weapons fall into place by physics, falling.h, as in the game), and
// its fires (its wanderyn_effect fires, and each wall torch's own), which burn; and its
// darklings and golem; and the player's oar, sword or crossbow (whose bolts fly here). What a soldier, a
// darkling and the golem do is the game's own scripts (scripts/soldier.gd, darkling.gd, golem.gd, on creature.gd, as
// the C++ in *_gen.h), each on the engine's actor (actor.h); here are who there is, for them to
// see, and how each looks. Who picks up what, what a swing does and what a bolt does are the game's own rules
// too (pickup_gen.h, weapon_gen.h, crossbow_gen.h), with their bodies here. All are drawn as sprites. The
// game's story_manager.gd and level_loader.gd do the rest in Godot; this is the same as
// far as a demo needs. They are all bodies in the player's own world (walk_player.h's simulator), each moved by
// pmove toward the velocity its script asks for, as in Godot (addons/lite/actor.gd): so they meet
// the map, each other and the player, and the player meets them. A line is a caption
// shown for as long as the game's recording of it plays. The portal's frame always stands; its swirl
// shows when the story says (when the golem dies).
#pragma once
#include <stdint.h>
#include <string.h>

#include "actor.h"
#include "anims.h"
#include "angle.h"
#include "caption.h"
#include "crossbow_gen.h"
#include "darkling_gen.h"
#include "draw_list.h"
#include "falling.h"
#include "floor.h"
#include "golem_gen.h"
#include "kind.h"
#include "lines_gen.h"
#include "map.h"
#include "mover.h"
#include "pickup_gen.h"
#include "shots.h"
#include "soldier_gen.h"
#include "space.h"
#include "vec.h"
#include "sprites.h"
#include "story.h"
#include "walk_player.h"
#include "weapon_gen.h"

namespace cast {

using space::cos1024;
using space::distance;
using space::length;
using space::metre;
using space::mul;
using space::sin1024;
using space::way_x;
using space::vec;
using space::way_z;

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

// Someone here, by number: the story's actors (the player and the soldiers) by theirs, then the
// darklings, then the golem; or nobody.
constexpr int max_darklings = 16;
struct who {
	int8_t n = -1;
	static constexpr int first_darkling = story::actors, the_golem = first_darkling + max_darklings;
	static constexpr who of(int n) { return { static_cast<int8_t>(n) }; }
	bool operator==(const who & b) const { return n == b.n; }
	bool operator!=(const who & b) const { return n != b.n; }
};

// A vec as the engine's functions on arrays take it.
struct at {
	int32_t v[3];
	at(const vec & p) { p.onto(v); }
	operator const int32_t *() const { return v; }
};
constexpr bool within(int32_t d, int32_t r) { return d < r && -d < r; }
inline int64_t apart(const vec & a, const vec & b, bool flat) { return distance(at(a), at(b), flat); }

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
	crossbow::brain<bolt, vec> mind; // a bolt's

	void launch(const vec & from, const vec & velocity) {
		from.onto(pos);
		velocity.onto(vel);
	}
	int32_t targets() const;
	bool target_here(int32_t i) const;
	vec target_at(int32_t i) const;
	bool struck(int32_t i) const;
	void hurt(int32_t i, real damage);
	void vanish() { flying = false; }
	void explode(const vec &) {} // shots.h shows its burst
};
constexpr int max_bolts = 8;
constexpr uint32_t rock_life_ms = 5000, burst_ms = 400, smoke_ms = 750;

// A wall torch's fire, from the torch's origin (scenes/entities/torch.tscn's Flame): up, and out
// along the torch's +Z (its sprite's row 0), in Q16 map units.
constexpr int32_t torch_fire_up = metre * 6 / 5, torch_fire_out = metre * 13 / 20;
constexpr int32_t swirl_up = metre * 9 / 5; // portal_sprite.gd's setup: its middle over its entity

// The creatures: the game's scripts, each on an actor (actor.h) with what its script leaves abstract, and how it is
// drawn. Their sounds are Godot's alone, so far.

// A soldier (scripts/soldier.gd).
struct soldier_look {
	static anims::anim sheet_anim(int32_t a) {
		switch (a) {
		case soldier::WALKING:
		case soldier::RUNNING:
		case soldier::CHARGING:
			return anims::run;
		case soldier::TALKING:
			return anims::talk;
		case soldier::FALLING:
			return anims::die;
		default:
			return anims::idle;
		}
	}
	// How long each he plays once lasts (his model's, soldier.glb).
	static uint32_t once_ms(int32_t a) { return a == soldier::STRIKING || a == soldier::FALLING ? 725 : 0; }
};
struct soldier_host : actor::actor<troupe, who, soldier_look> {
	uint8_t line = 0; // speaking it while speak_ms is left
	uint32_t speak_ms = 0;
	who told; // to face them: his sprite can't turn its head, so he turns whole

	bool is_speaking() const { return speak_ms > 0; }
	void attend(real dt) {
		if (here(told))
			turn_toward(place_of(told) - global_position, soldier::Soldier<soldier_host>::TURN_SPEED, dt);
	}
	void swing() {}
	void pained() {}
	void died() { speak_ms = 0; }
};
using soldier_body = soldier::Soldier<soldier_host>;
// A soldier's fall reaches further forward than his cell, so render_sprites.gd draws it FALL_BACK
// back along his +Z: drawn this far forward again, it lands where he fell.
constexpr int32_t soldier_fall_forward = metre * 3 / 5;

// A darkling (scripts/darkling.gd).
struct darkling_look {
	static anims::anim sheet_anim(int32_t a) {
		switch (a) {
		case darkling::WALKING:
			return anims::run;
		case darkling::ROLLING:
			return anims::roll;
		case darkling::STANDING_UP:
			return anims::stand;
		case darkling::STRIKING:
			return anims::attack;
		case darkling::LEAPING:
			return anims::leap;
		case darkling::FALLING:
			return anims::die;
		default:
			return anims::idle;
		}
	}
	// How long each it plays once lasts (its model's, darkling.glb).
	static uint32_t once_ms(int32_t a) {
		return a == darkling::STANDING_UP ? 580 : a == darkling::STRIKING ? 725 : a == darkling::LEAPING || a == darkling::FALLING ? 967 : 0;
	}
};
struct darkling_host : actor::actor<troupe, who, darkling_look> {
	who named; // who the map says it goes for first

	who first_target() const { return here(named) ? named : who {}; }
	int32_t prey() const { return story::actors; }
	who prey_at(int32_t i) const { return here(who::of(i)) ? who::of(i) : who {}; }
	void become_meteor() {}
	void crash() {}
	void swing() {}
	void pained() {}
	void died() {}
};
using darkling_body = darkling::Darkling<darkling_host>;

// The golem (scripts/golem.gd).
struct golem_look {
	static anims::anim sheet_anim(int32_t a) {
		return a == golem::WALKING ? anims::run : a == golem::ROARING ? anims::roar : a == golem::THROWING ? anims::attack
		     : a == golem::FALLING ? anims::die : anims::idle;
	}
	// How long each it plays once lasts (golem.tscn's).
	static uint32_t once_ms(int32_t a) { return a == golem::ROARING ? 2900 : a == golem::THROWING || a == golem::FALLING ? 967 : 0; }
};
struct golem_host : actor::actor<troupe, who, golem_look> {
	uint32_t speak_ms = 0; // its "ROAR!" captioned this much longer, as a soldier's line

	void roar() { speak_ms = golem_look::once_ms(golem::ROARING); }
	void launch_rock(const vec & from, const vec & velocity);
	void pained() {}
	void died() {}
};
using golem_body = golem::Golem<golem_host>;
// Its height for a bolt (its capsule's 4 m, 0.4 m round).
constexpr int32_t golem_height = metre * 4, golem_half = metre * 2 / 5;

class troupe {
	// f of whoever w is, one of the cast (not the player).
	template <class F> auto with(who w, F f) const {
		return w.n < who::first_darkling ? f(cast_[w.n]) : w.n < who::the_golem ? f(darklings_[w.n - who::first_darkling]) : f(golem_);
	}
	template <class F> auto with(who w, F f) {
		return w.n < who::first_darkling ? f(cast_[w.n]) : w.n < who::the_golem ? f(darklings_[w.n - who::first_darkling]) : f(golem_);
	}

public:
	// What the actors ask of the world (actor.h).
	who player() const { return facts_ ? who::of(story::PLAYER) : who {}; }
	bool here(who w) const {
		if (w.n <= story::PLAYER)
			return w.n == story::PLAYER && facts_;
		return with(w, [](const auto & a) { return a.there && !a.is_dead; });
	}
	vec place_of(who w) const {
		if (w.n > story::PLAYER)
			return with(w, [](const auto & a) { return a.global_position; });
		if (!facts_)
			return {};
		vec feet = vec::of(facts_->pos[story::PLAYER]); // its origin, the middle of its box
		feet.y -= player_half;
		return feet;
	}
	int32_t kind_of(who w) const {
		return w.n < 0                       ? -1
		     : w.n == story::PLAYER         ? soldier::PLAYER
		     : w.n < who::first_darkling ? soldier::SOLDIER
		     : w.n < who::the_golem      ? soldier::DARKLING
		                                 : soldier::GOLEM;
	}
	bool attacks(who w) {
		return w.n > story::PLAYER && with(w, [](auto & a) { return a.attacking(); });
	}
	// The player, whom the game never hurts, carries on.
	void hurt(who w, int32_t amount, who by) {
		if (w.n > story::PLAYER)
			with(w, [&](auto & a) { return a.take_damage(amount, by); });
	}
	int touching(who me, who * out, int most) const {
		const vec feet = place_of(me);
		int n = 0;
		each_other(me, [&](who w, const vec & p) {
			// First by the box around it, in 32 bits: nearly everyone is out of that, and a root is slow.
			constexpr int32_t box = touch + 32; // apart() rounds down by less than this
			if (within(p.x - feet.x, box) && within(p.z - feet.z, box) && within(p.y - feet.y, 2 * metre) && n < most &&
			    apart(feet, p, true) < touch)
				out[n++] = w;
			return n < most;
		});
		return n;
	}
	bool crowded(who me) const {
		const at feet(place_of(me));
		return !each_other(me, [&](who, const vec & p) { return !mover::near(at(p), feet); });
	}
	// Whether the line from a to b meets nothing of the level, the map or the ground: a ray at the
	// world's geometry only, the bodies left out, as actor.gd's.
	bool clear_line(const vec & a, const vec & b) const { return !world_ || mover::clear_line(*world_, at(a), at(b)); }
	space::dice & dice() { return dice_; }

	// The player's world (walk.h's, made anew at each generation): the soldiers' and darklings'
	// bodies go in it at the next step.
	void use_world(walk_player::player_world * w, uint32_t generation) {
		world_ = w;
		world_gen_ = generation;
	}

	// The map's soldiers and props (a map without any has none), on its ground.
	void enter(const uint8_t * blob) {
		world_made_ = UINT32_MAX;
		for (soldier_body & s : cast_)
			s = soldier_body {};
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
				const story::Actor actor = who_of(name);
				if (actor == story::nobody)
					continue;
				put(cast_[actor], cast::who::of(actor), sprites::sheet_of(name), e, yaw);
			} else if (what.is("Darkling")) {
				if (num_darklings_ == max_darklings)
					continue;
				darkling_body & d = darklings_[num_darklings_];
				d = darkling_body {};
				put(d, who::of(who::first_darkling + num_darklings_++), sprites::sheet_of("Darkling"), e, yaw);
				const char * target = e.get("target", "Player");
				const story::Actor first = strcmp(target, "Player") == 0 ? story::PLAYER : who_of(target);
				d.named = first == story::nobody ? who {} : who::of(first);
				d.start(e.number("body") == 1); // only body 1 falls from the sky (darkling_look.gd's setup)
			} else if (what.is("Golem")) {
				put(golem_, who::of(who::the_golem), sprites::sheet_of("Golem"), e, yaw);
				golem_.start();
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

	// What the golem is doing (golem::State_names), and its health in
	// thousandths; null if there is none. For the simulator.
	const char * golem_report(int32_t & health) const {
		health = golem_.health;
		return golem_.there ? golem::State_names[golem_.doing] : nullptr;
	}
	// What each darkling is doing, a letter each for its state ("W" waiting, "R" rolling,
	// "C" chasing...), "x" dead, "-" gone, into out (ended by a zero); how many. For the simulator.
	int darklings_report(char * out, int size) const {
		int n = 0;
		for (; n < num_darklings_ && n < size - 1; n++) {
			const darkling_body & d = darklings_[n];
			out[n] = !d.there ? '-' : d.is_dead ? 'x' : "SWRTICAJ"[d.doing];
		}
		out[n] = 0;
		return n;
	}
	// A hash of everyone's state, h on (FNV-1a): where each body is and faces, its state
	// and its health, the bolts, the dice and the clock. For the simulator's check that the world
	// ticks the same at any frame rate.
	uint64_t hash(uint64_t h) const {
		auto mix = [&](int64_t v) {
			for (int i = 0; i < 8; i++, v >>= 8)
				h = (h ^ static_cast<uint8_t>(v)) * 1099511628211ull;
		};
		auto mix3 = [&](const int32_t * v) { mix(v[0]), mix(v[1]), mix(v[2]); };
		for (const soldier_body & s : cast_)
			mix3(at(s.global_position)), mix(s.yaw), mix(s.health), mix(s.anim_ms);
		for (int i = 0; i < num_darklings_; i++) {
			const darkling_body & d = darklings_[i];
			mix3(at(d.global_position)), mix(d.yaw), mix(d.there), mix(d.doing), mix(d.health), mix(d.anim_ms);
		}
		mix3(at(golem_.global_position)), mix(golem_.yaw), mix(golem_.doing), mix(golem_.health);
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
		auto consider = [&](const vec & feet, int32_t up, bool g) {
			const int32_t chest[3] = { feet.x, feet.y + up, feet.z };
			const int64_t dx = (int64_t(chest[0]) - eye[0]) >> 8, dz = (int64_t(chest[2]) - eye[2]) >> 8;
			if (dx * dx + dz * dz >= best || !sees(eye, chest))
				return;
			best = dx * dx + dz * dz;
			memcpy(out, chest, sizeof chest);
			is_golem = g;
		};
		for (int n = 0; n < num_darklings_; n++)
			if (darklings_[n].there && darklings_[n].visible && !darklings_[n].is_dead)
				consider(darklings_[n].global_position, metre * 3 / 4, false);
		if (golem_.there && !golem_.is_dead)
			consider(golem_.global_position, golem_height / 2, true);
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
			if (cast_[a].there && cast_[a].sheet >= 0)
				return true;
		return num_props_ > 0 || num_darklings_ > 0 || golem_.there;
	}

	// What the story sees: the soldiers there, where, and who is speaking.
	void report(story::facts<int32_t> & f) const {
		f.voice_waiting = false;
		for (int a = story::BOB; a < story::actors; a++) {
			const soldier_body & s = cast_[a];
			f.present[a] = s.there && !s.is_dead;
			f.speaking[a] = f.present[a] && s.speak_ms > 0;
			f.voice_waiting |= f.speaking[a];
			s.global_position.onto(f.pos[a]);
		}
		f.has[story::PORTAL] = has_swirl_; // story_manager.gd's: the portal sprite's place
		memcpy(f.at[story::PORTAL], swirl_, sizeof swirl_);
		f.golem = golem_.there;
		f.golem_roaring = golem_.there && golem_.doing == golem::ROAR;
		f.golem_dead = golem_.there && golem_.is_dead;
	}

	// A command of the story's for a soldier; the rest are the game's.
	void obey(const story::command & c) {
		if (c.who < story::BOB || c.who >= story::actors || !here(who::of(c.who)))
			return;
		soldier_body & s = cast_[c.who];
		switch (c.what) {
		case story::act::face:
			s.target = s.told = who::of(c.target);
			break;
		case story::act::say:
			s.line = c.arg;
			s.speak_ms = line_ms(static_cast<story::Actor>(c.who), c.arg);
			s.target = s.told = who::of(c.target);
			s.talk();
			break;
		case story::act::walk:
			if (facts_ && facts_->has[c.arg]) {
				s.told = who {};
				s.walk_to(vec::of(facts_->at[c.arg]));
			}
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
		each_body([](auto & a) { a.was = a.global_position; });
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
		for (int i = 0; i < num_darklings_; i++)
			if (darklings_[i].there)
				actor::tick(darklings_[i], dt_ms);
		if (golem_.there) {
			golem_.speak_ms = golem_.speak_ms > dt_ms ? golem_.speak_ms - dt_ms : 0;
			actor::tick(golem_, dt_ms);
		}
		step_bolts(dt_ms);
		for (int a = story::BOB; a < story::actors; a++) {
			soldier_body & s = cast_[a];
			if (!s.there)
				continue;
			s.speak_ms = s.speak_ms > dt_ms ? s.speak_ms - dt_ms : 0;
			// Walking plays the run slower, as far as the feet go.
			actor::tick(s, dt_ms, s.anim == soldier::WALKING ? dt_ms * 13 / 38 : dt_ms);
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
			const soldier_body & s = cast_[a];
			if (!s.there || s.sheet < 0)
				continue;
			int32_t pos[3];
			space::between(at(s.was), at(s.global_position), a, pos);
			if (!s.is_dead) {
				list.add(s.sheet, [&] { return s.column(); }, s.yaw >> 8, pos);
				continue;
			}
			// Fallen: forward along his +Z, which faces his yaw less a quarter turn (model_facing).
			const int z_yaw = ((s.yaw >> 8) - model_facing) & 1023;
			const int32_t fell[3] = { pos[0] + mul(soldier_fall_forward, way_x(z_yaw)), pos[1],
				                      pos[2] + mul(soldier_fall_forward, way_z(z_yaw)) };
			list.add(s.sheet, [&] { return s.column(); }, s.yaw >> 8, fell);
		}
		for (int i = 0; i < num_darklings_; i++) {
			const darkling_body & d = darklings_[i];
			if (d.there && d.visible && d.sheet >= 0) {
				int32_t pos[3];
				space::between(at(d.was), at(d.global_position), a, pos);
				list.add(d.sheet, [&] { return d.column(); }, d.yaw >> 8, pos);
			}
		}
		if (golem_.there && golem_.sheet >= 0) {
			int32_t pos[3];
			space::between(at(golem_.was), at(golem_.global_position), a, pos);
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
		if (golem_.there && golem_.speak_ms && !golem_.is_dead) { // its roar, while it lasts: one row
			strcpy(out[0], "GOLEM: ");
			strcat(out[0], lines::golem_roar);
			return 1;
		}
		for (int a = story::BOB; a < story::actors; a++) {
			const soldier_body & s = cast_[a];
			if (!s.there || !s.speak_ms)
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

	const soldier_body & operator[](story::Actor a) const { return cast_[a]; }

private:
	friend struct golem_host;
	friend struct bolt;
	soldier_body cast_[story::actors];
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
			if (d.there && d.visible && distance(chest, centre_of(d), false) < weapon_reach)
				d.take_damage(damage, player());
		}
		if (golem_.there && distance(chest, centre_of(golem_), false) < weapon_reach)
			golem_.take_damage(damage, player());
	}

	// Three quarters of a metre up someone (weapon.gd's creature_center).
	template <class A> static at centre_of(const A & a) { return vec { a.global_position.x, a.global_position.y + metre * 3 / 4, a.global_position.z }; }

	// The crossbow's shot: a bolt from the eye, along the look.
	void fire() {
		const int32_t across = cos1024(aim_pitch_);
		bolt & b = shots::free_of(bolts_);
		b.world = this;
		b.mind.body = &b;
		b.mind.fire(vec::of(aim_eye_), { mul(metre, mul(across, way_x(aim_yaw_))), mul(metre, sin1024(aim_pitch_)),
		                                        mul(metre, mul(across, way_z(aim_yaw_))) });
	}

	// The golem's rock (golem.gd's launch_rock).
	void launch_rock(const vec & from, const vec & velocity) {
		bolt & b = shots::free_of(bolts_);
		b.rock = true;
		from.onto(b.pos);
		velocity.onto(b.vel);
	}

	// Each bolt or rock flies on, stopped by the first thing it meets, the level or a body: a
	// bolt's trace leaves the player out (the player's world), a rock's the golem (its own); and a
	// bolt meets the golem's whole height, taller than its body's box.
	void step_bolts(uint32_t dt_ms) {
		for (bolt & b : bolts_) {
			auto meets_golem = [&](const int32_t from[3], int32_t to[3]) {
				if (b.rock || !golem_.there || golem_.is_dead)
					return false;
				const vec & g = golem_.global_position;
				constexpr int32_t slack = 2 << 16; // a little wider than its body, which may have stopped the trace
				const int32_t lo[3] = { g.x - golem_half - slack, g.y - slack, g.z - golem_half - slack };
				const int32_t hi[3] = { g.x + golem_half + slack, g.y + golem_height + slack, g.z + golem_half + slack };
				return b.golem_struck = space::segment_box(from, to, lo, hi, to);
			};
			walk_player::player_world * const through = !b.rock ? world_ : golem_.physical.in ? &golem_.physical.world : nullptr;
			// A bolt's life is its brain's.
			const bool met = shots::step(b, dt_ms, b.rock ? rock_life_ms : UINT32_MAX, b.rock ? smoke_ms : burst_ms, through, meets_golem);
			if (b.rock)
				continue;
			if (met)
				b.mind.met(vec::of(b.pos));
			else if (b.flying)
				b.mind.think(static_cast<int32_t>(dt_ms));
		}
	}

	// Whom a bolt can hurt (bolt::targets), target i: a darkling, a soldier or, neither, the golem,
	// whose roar may turn a blow.
	int targets() const { return num_darklings_ + num_soldiers + 1; }
	who target(int i) const {
		return who::of(i < num_darklings_                  ? who::first_darkling + i
		               : i < num_darklings_ + num_soldiers ? story::BOB + i - num_darklings_
		                                                   : who::the_golem);
	}
	static constexpr int num_soldiers = story::actors - story::BOB;

	// f of each of the cast.
	template <class F> void each_body(F f) {
		for (int a = story::BOB; a < story::actors; a++)
			f(cast_[a]);
		for (int i = 0; i < num_darklings_; i++)
			f(darklings_[i]);
		f(golem_);
	}
	// f(who, their feet) of everyone standing in the world but me, the player first, while it says true; false if it
	// didn't of someone.
	template <class F> bool each_other(who me, F f) const {
		if (facts_ && !f(who::of(story::PLAYER), place_of(who::of(story::PLAYER))))
			return false;
		auto one = [&](const auto & a) { return !a.there || !a.solid || a.me == me || f(a.me, a.global_position); };
		for (int a = story::BOB; a < story::actors; a++)
			if (!one(cast_[a]))
				return false;
		for (int i = 0; i < num_darklings_; i++)
			if (!one(darklings_[i]))
				return false;
		return one(golem_);
	}

	// Someone the map puts here, on its ground.
	template <class A> void put(A & a, who me, int sheet, const map::entity & e, int yaw) {
		a.world = this;
		a.me = me;
		a.there = true;
		a.sheet = sheet;
		a.global_position = vec::of(e.pos);
		a.global_position.y = floor_.feet_at(e.pos);
		a.yaw = yaw << 8;
	}

	// Everyone's body, in the world as it is now made: whoever isn't solid out of the way.
	void embody() {
		world_made_ = world_gen_;
		each_body([&](auto & a) {
			if (!a.there)
				return;
			mover::add(a.physical, *world_, at(a.global_position));
			if (!a.solid)
				mover::park(a.physical);
		});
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

inline bool prop::give() {
	world->hold(index);
	return true;
}

inline void golem_host::launch_rock(const vec & from, const vec & velocity) { world->launch_rock(from, velocity); }

// A bolt's body, as scripts/bolt.gd's functions of the same names.

inline int32_t bolt::targets() const { return world->targets(); }

// There, alive, and in the open.
inline bool bolt::target_here(int32_t i) const {
	const who w = world->target(i);
	return world->here(w) && world->with(w, [](const auto & a) { return a.solid; });
}

inline vec bolt::target_at(int32_t i) const { return world->place_of(world->target(i)); }

// Each body is a box over its feet (mover.h's), so the one whose box the bolt stopped at is the
// one it struck; the golem, struck when the bolt met its height.
inline bool bolt::struck(int32_t i) const {
	const who w = world->target(i);
	if (w.n == who::the_golem)
		return golem_struck;
	const vec feet = world->place_of(w);
	constexpr int32_t half = 16 << 16, height = 72 << 16, slack = 2 << 16; // hull 1's box
	return pos[0] - feet.x < half + slack && feet.x - pos[0] < half + slack && pos[2] - feet.z < half + slack &&
	       feet.z - pos[2] < half + slack && pos[1] > feet.y - slack && pos[1] < feet.y + height + slack;
}

inline void bolt::hurt(int32_t i, real damage) { world->hurt(world->target(i), damage, world->player()); }

} // namespace cast
