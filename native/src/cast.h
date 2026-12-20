// What a map's things do on a native build: the story's soldiers (Bob, Jeff and Fred on the
// island), where the map puts them, the story's commands carried out (walking to its points,
// turning, speaking) and what the story sees of them; and its props, which stand where the map
// puts them (the lifeboat and the weapons, which fall into place in the game, on the ground), and
// its fires (its wanderyn_effect fires, and each wall torch's own), which burn; and its
// darklings, whose brain is the game's own (darkling.h), with bodies here; and the player's oar
// or sword. Who picks up what, what a swing does and how a blow lands are the game's own rules
// too (item.h, creature.h), with their bodies here. All are drawn as sprites. The game's scripts/soldier.gd, story_manager.gd and level_loader.gd do
// this in Godot; this is the same as far as a demo needs. Soldiers walk straight to a point over
// the island's ground (no physics: nothing stops them), and a line is a caption shown for as long
// as the game's recording of it plays. The portal shows when the story says.
#pragma once
#include <stdint.h>
#include <string.h>

#include "angle.h"
#include "creature.h"
#include "darkling.h"
#include "item.h"
#include "ground_trace.h"
#include "map.h"
#include "render.h"
#include "sprites.h"
#include "story.h"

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

// What each recorded line says, from line 1. The game has only the recordings, so these were
// written down from them by speech-to-text (faster-whisper) and checked by ear.
inline const char * line_text(story::Actor who, int line) {
	static const char * const bob[] = {
		"Now that was an incredible storm. It's pretty hard to believe that you're the only survivor. "
		"Well, we still take any help we can get. The others are all back at the outpost, so we had "
		"better hurry. You can follow me.",
		"Oh, by the way, my crossbow was broken on the way here, so I'm not much good on the way back. "
		"You'd better be ready to use that oar. Let's make a run for it.",
		"Look out! Here they come!",
	};
	static const char * const jeff[] = {
		"Just you, huh? Well, at least someone made it back.",
		"We go for it, that's what. That portal has to be closed before anything else gets through it.",
		"We don't have to. There's a cellar on the north side. Hopefully it's still open. That is our "
		"only chance.",
		"Well okay then, we've got a sword back in the shack over there. Grab it and follow us.",
		"Will you come with us or not? Man, you better hurry up.",
		"Hey, Fred! Oh man, we lost another one. Unbelievable.",
		"Oh man, not again!",
	};
	static const char * const fred[] = {
		"Huh, so now what?",
		"That castle's locked up tight. We can't just walk in.",
		"You're the boss.",
		"Incoming!",
	};
	const char * const * t = who == story::BOB ? bob : who == story::JEFF ? jeff : fred;
	const int n = who == story::BOB ? 3 : who == story::JEFF ? 7 : 4;
	return line >= 1 && line <= n ? t[line - 1] : "";
}

// The game's models face their local +X; level_loader.gd turns each a quarter turn on from its
// entity's yaw, so their sprites' +Z (row 0) faces the yaw less a quarter turn.
constexpr int model_facing = 256;

class troupe;

struct prop {
	int sheet = -1;
	int32_t pos[3] {}; // Q16 map units: where its origin stands
	int yaw = 0; // 1024 to a turn: its sprite's row 0
	bool shown = true;
	bool portal = false; // shown when the story says
	bool kind_oar = false, kind_sword = false; // the player picks these up
	bool burns = false; // a fire: its frames loop, each fire at its own place in them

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

// A wall torch's fire, from the torch's origin (scenes/entities/torch.tscn's Flame): up, and out
// along the torch's +Z (its sprite's row 0), in Q16 map units.
constexpr int32_t torch_fire_up = metre * 6 / 5, torch_fire_out = metre * 13 / 20;

struct soldier {
	bool here = false;
	int sheet = -1;
	int32_t pos[3] {}; // the feet, Q16 map units
	int yaw = 0; // 1024 to a turn, Q8 (yaw >> 8 is the renderer's)
	story::Point going = story::no_point;
	story::Actor facing = story::nobody; // turns to them while standing
	uint8_t line = 0; // speaking it while speak_ms is left
	uint32_t speak_ms = 0, anim_ms = 0;
	sprites::anim anim = sprites::idle;
	bool dead = false; // a darkling's blow: gone (the sheets have no fall)

	// The health brain's body (scripts/creature.gd's and soldier.gd's).
	void hit() {}
	void die() {
		dead = true;
		speak_ms = 0;
	}
	health::brain<soldier> life;
};

// How long each animation a darkling plays once lasts, ms (its model's, darkling.glb).
inline uint32_t darkling_once_ms(sprites::anim a) {
	return a == sprites::stand ? 580 : a == sprites::attack ? 725 : a == sprites::leap || a == sprites::die ? 967 : 0;
}

// A darkling's body: what its brain (scripts/darkling/darkling_brain.gd) sees and does, as
// scripts/darkling.gd's in Godot. It moves without the player's physics: straight at its speed,
// falling onto the ground or the map's floors, stopped by the map's walls at its chest.
struct darkling_body {
	using real = int32_t; // the brain's: millimetres and milliseconds

	troupe * world = nullptr;
	bool here = false; // on this map, and not yet gone after dying
	bool hidden = false; // waiting unseen
	bool dead = false;
	int sheet = -1;
	int32_t pos[3] {}, spawn[3] {}; // the feet, Q16 map units
	int32_t vel[3] {}; // Q16 map units a second
	int yaw = 0; // 1024 to a turn, Q8
	bool gravity = true, floor = false, wall = false;
	int8_t target = -1; // a story::Actor, or -1
	int8_t named = -1; // who it goes for first
	uint32_t dead_ms = 0;
	sprites::anim anim = sprites::idle;
	uint32_t anim_ms = 0;
	bool once = false; // anim plays once
	darkling::brain<darkling_body> mind;
	health::brain<darkling_body> life;

	// The health brain's body (scripts/creature.gd's): hurt, it turns on the player, whose blows
	// alone reach it here; dead, it falls, and is gone five seconds on.
	void hit() { target = story::PLAYER; }
	void die() {
		dead = true;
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
	void animate(darkling::Anim a) {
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
		return once ? sprites::column_once(sheet, anim, anim_ms) : sprites::column_of(sheet, anim, anim_ms);
	}
};
constexpr int max_darklings = 16;

class troupe {
public:
	// The map's soldiers and props (a map without any has none), on its ground.
	void enter(const uint8_t * blob) {
		for (soldier & s : cast_)
			s = soldier {};
		num_props_ = 0;
		num_darklings_ = 0;
		held_ = -1;
		swing_ms_ = 0;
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
			} else if (strcmp(t[i].kind, "Effect") == 0) {
				// A tall torch's fire or a campfire; a wall torch's comes with the torch, and the
				// portal's swirl isn't drawn.
				static const char * const fires[] = { nullptr, "Tallfire", "Campfire" };
				if (t[i].body >= 1 && t[i].body <= 2)
					add_fire(fires[t[i].body], t[i].pos);
			} else if (num_props_ < max_props) {
				prop & p = props_[num_props_];
				p = prop {};
				p.sheet = sprites::sheet_of(t[i].kind);
				if (p.sheet < 0)
					continue;
				num_props_++;
				memcpy(p.pos, t[i].pos, sizeof p.pos);
				p.yaw = yaw;
				p.portal = strcmp(t[i].kind, "Portal") == 0;
				p.kind_oar = strcmp(t[i].kind, "Oar") == 0;
				p.kind_sword = strcmp(t[i].kind, "Sword") == 0;
				p.world = this;
				p.index = num_props_ - 1;
				p.grab.body = &p;
				p.shown = !p.portal;
				if (strcmp(t[i].kind, "Torch") == 0) {
					const int32_t at[3] = { p.pos[0] + mul(torch_fire_out, cos1024(yaw)),
					                        p.pos[1] + mul(torch_fire_out, sin1024(yaw)), p.pos[2] + torch_fire_up };
					add_fire("Torchfire", at);
				}
				// What falls into place in the game (its RigidBody3D) falls here too, to the first
				// floor under it: the map's solid, or the ground or the water.
				if (strcmp(t[i].kind, "Lifeboat") == 0 || strcmp(t[i].kind, "Sword") == 0 ||
				    strcmp(t[i].kind, "Oar") == 0)
					drop(p.pos);
			}
		}
	}

	// The player's blow with what they hold (the oar or the sword, as scripts/weapon.gd's use()):
	// every darkling within reach of their chest is hurt. Nothing while the last swing lasts, or
	// with nothing held.
	void swing() {
		if (held_ >= 0 && facts_)
			blow_.use();
	}

	// What each darkling is doing, a letter each for its brain's state ("W" waiting, "R" rolling,
	// "C" chasing...), "x" dead, "-" gone, into out (ended by a zero); how many. For the simulator.
	int darklings_report(char * out, int size) const {
		int n = 0;
		for (; n < num_darklings_ && n < size - 1; n++) {
			const darkling_body & d = darklings_[n];
			out[n] = !d.here ? '-' : d.dead ? 'x' : "SWRTICAJD"[d.mind.state];
		}
		out[n] = 0;
		return n;
	}
	// What the player holds ("Oar", "Sword"), or null.
	const char * held_name() const { return held_ < 0 ? nullptr : held_kind_; }
	// The darklings the last swing hit.
	int hits() const { return hits_; }
	bool swinging() const { return swing_ms_ > 0; }

	// Anything to draw: the renderer then keeps depth even without ground (render.h's keep_depth).
	bool has_sprites() const {
		for (int a = story::BOB; a < story::actors; a++)
			if (cast_[a].here && cast_[a].sheet >= 0)
				return true;
		return num_props_ > 0 || num_darklings_ > 0;
	}

	// What the story sees: the soldiers there, where, and who is speaking.
	void report(story::facts<int32_t> & f) const {
		f.voice_waiting = false;
		for (int a = story::BOB; a < story::actors; a++) {
			const soldier & s = cast_[a];
			f.present[a] = s.here && !s.dead;
			f.speaking[a] = f.present[a] && s.speak_ms > 0;
			f.voice_waiting |= f.speaking[a];
			memcpy(f.pos[a], s.pos, sizeof s.pos);
		}
	}

	// A command of the story's for a soldier; the rest are the game's.
	void obey(const story::command & c) {
		if (c.who < story::BOB || c.who >= story::actors || !cast_[c.who].here || cast_[c.who].dead)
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
	// The story's commands for the scene rather than a soldier.
	void see(const story::command & c) {
		if (c.what == story::act::show_portal)
			for (int i = 0; i < num_props_; i++)
				if (props_[i].portal)
					props_[i].shown = true;
	}

	// dt_ms on: walking, turning, speaking, animating. f: where everyone and every point is.
	void step(uint32_t dt_ms, const story::facts<int32_t> & f) {
		clock_ms_ += dt_ms;
		facts_ = &f;
		if (swing_ms_) {
			swing_ms_ = swing_ms_ > dt_ms ? swing_ms_ - dt_ms : 0;
			if (!swing_ms_)
				blow_.finished();
		}
		for (int i = 0; i < num_props_; i++)
			if (props_[i].kind_oar || props_[i].kind_sword)
				props_[i].grab.think(static_cast<int32_t>(dt_ms));
		pick_up();
		step_darklings(dt_ms);
		for (int a = story::BOB; a < story::actors; a++) {
			soldier & s = cast_[a];
			s.life.think(static_cast<int32_t>(dt_ms));
			if (!s.here || s.dead)
				continue;
			s.speak_ms = s.speak_ms > dt_ms ? s.speak_ms - dt_ms : 0;
			const sprites::anim was = s.anim;
			int32_t speed = 0;
			const int32_t * to = nullptr; // what to turn toward
			if (s.going != story::no_point && f.has[s.going]) {
				const int32_t * p = f.at[s.going];
				const int64_t dx = int64_t(p[0]) - s.pos[0], dy = int64_t(p[1]) - s.pos[1];
				const int64_t d = isqrt(dx * dx + dy * dy);
				if (d < arrive) {
					s.going = story::no_point;
				} else {
					speed = d > 2 * arrive ? run_speed : walk_speed;
					int64_t move = int64_t(speed) * dt_ms / 1000;
					if (move > d)
						move = d;
					s.pos[0] += static_cast<int32_t>(dx * move / d);
					s.pos[1] += static_cast<int32_t>(dy * move / d);
					s.pos[2] = feet_at(s.pos);
					to = p;
				}
			}
			if (!to && s.facing != story::nobody && f.present[s.facing])
				to = f.pos[s.facing];
			if (to)
				turn(s, angle_of(int64_t(to[0]) - s.pos[0], int64_t(to[1]) - s.pos[1]), dt_ms);
			s.anim = speed ? sprites::run : s.speak_ms ? sprites::talk : sprites::idle;
			if (s.anim != was)
				s.anim_ms = 0;
			// Walking plays the run slower, as far as the feet go.
			s.anim_ms += speed == walk_speed ? dt_ms * 13 / 38 : dt_ms;
		}
	}

	// The soldiers' and props' sprites over the renderer's last frame, on the screen, the
	// farthest first.
	void draw(const sprites::screen & to, const int32_t eye[3]) const {
		struct item {
			int sheet, column, yaw;
			const int32_t * pos;
			int64_t dist;
		} items[story::actors + max_props + max_darklings];
		int n = 0;
		auto add = [&](int sheet, int column, int yaw, const int32_t * pos) {
			const int64_t dx = int64_t(pos[0]) - eye[0], dy = int64_t(pos[1]) - eye[1];
			const item it { sheet, column, yaw, pos, (dx >> 8) * (dx >> 8) + (dy >> 8) * (dy >> 8) };
			int i = n++;
			for (; i > 0 && items[i - 1].dist < it.dist; i--)
				items[i] = items[i - 1];
			items[i] = it;
		};
		for (int a = story::BOB; a < story::actors; a++) {
			const soldier & s = cast_[a];
			if (s.here && !s.dead && s.sheet >= 0)
				add(s.sheet, sprites::column_of(s.sheet, s.anim, s.anim_ms), s.yaw >> 8, s.pos);
		}
		for (int i = 0; i < num_darklings_; i++) {
			const darkling_body & d = darklings_[i];
			if (d.here && !d.hidden && d.sheet >= 0)
				add(d.sheet, d.column(), d.yaw >> 8, d.pos);
		}
		for (int i = 0; i < num_props_; i++)
			if (props_[i].shown) // each fire 211 ms on from the one before, so they don't flicker as one
				add(props_[i].sheet, props_[i].burns ? sprites::column_of(props_[i].sheet, sprites::idle, clock_ms_ + 211 * i) : 0,
				    props_[i].yaw, props_[i].pos);
		for (int i = 0; i < n; i++)
			sprites::draw(to, items[i].sheet, items[i].column, sprites::dir_of(items[i].yaw, items[i].pos, eye), items[i].pos);
	}

	// While someone speaks: "BOB: " and the line, wrapped into rows, the rows for how far into the
	// recording they are, at most caption_rows. Returns how many rows; 0 when nobody speaks.
	static constexpr int caption_cols = 29, caption_rows = 3;
	int caption(char (&out)[caption_rows][caption_cols + 1]) const {
		static const char * const names[] = { "", "BOB: ", "JEFF: ", "FRED: " };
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
			const int pages = (rows + caption_rows - 1) / caption_rows;
			const uint32_t whole = line_ms(static_cast<story::Actor>(a), s.line);
			const uint32_t gone = whole > s.speak_ms ? whole - s.speak_ms : 0;
			int page = static_cast<int>(uint64_t(gone) * pages / (whole ? whole : 1));
			page = page < pages ? page : pages - 1;
			int shown = 0;
			for (int r = page * caption_rows; r < rows && shown < caption_rows; r++, shown++) {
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
	soldier cast_[story::actors];
	prop props_[max_props];
	int num_props_ = 0;
	darkling_body darklings_[max_darklings];
	int num_darklings_ = 0;
	const story::facts<int32_t> * facts_ = nullptr; // this step's: where the player is
	int held_ = -1; // the prop the player holds
	char held_kind_[12] {};
	bool near_[max_props] {}; // the player within a prop's reach, last step
	uint32_t swing_ms_ = 0;
	int hits_ = 0;
	// The weapon brain's body (scripts/weapon.gd's): the swing lasts its time, and the blow hurts
	// every darkling within reach of the player's chest.
	struct blade {
		troupe * world = nullptr;
		void swing() { world->swing_ms_ = swing_ms; }
		void strike() { world->strike(); }
	};
	friend struct blade;
	friend struct prop;
	blade blade_;
	weapon::brain<blade> blow_;
	uint32_t seed_ = 12345; // the darklings' dice

	static constexpr uint32_t swing_ms = 500; // a swing lasts this long (the weapons' attack)
	static constexpr int32_t weapon_reach = metre * 3 / 2; // scripts/weapon.gd's attack_range
	static constexpr int32_t pickup_reach = metre * 13 / 10; // item.gd's 1 m, to the player's side
	// The player's origin is the middle of its box: its feet are half the box's 72 units under.
	static constexpr int32_t player_half = 36 << 16;
	static constexpr int32_t player_chest_up = metre * 3 / 2 - player_half; // weapon.gd: feet + 1.5 m
	static constexpr int32_t touch = metre * 7 / 10; // two bodies this near across the ground touch
	static constexpr int32_t gravity = metre * 147 / 10; // Godot's 9.8, times creature.gd's 1.5
	static constexpr int32_t step_up = metre * 45 / 100; // a darkling climbs this onto a floor

	// The oar and the sword: picked up as the player comes within reach (item.gd's area), what
	// they held dropped at their feet.
	void pick_up() {
		const int32_t * o = facts_->pos[story::PLAYER];
		for (int i = 0; i < num_props_; i++) {
			prop & p = props_[i];
			const bool weapon = p.kind_oar || p.kind_sword;
			const bool near = weapon && distance(o, p.pos, true) < pickup_reach &&
			                  o[2] - player_half - p.pos[2] < 2 * metre && p.pos[2] - o[2] < 2 * metre;
			if (near && !near_[i]) // coming into its reach (item.gd's body_entered)
				p.grab.touched();
			near_[i] = near;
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
			near_[held_] = true;
		}
		held_ = i;
		strcpy(held_kind_, props_[i].kind_sword ? "Sword" : "Oar");
	}

	// The blow of what the player holds (scripts/weapon.gd's _do_attack): every darkling within
	// reach of their chest is hurt.
	void strike() {
		const int32_t damage = strcmp(held_name(), "Sword") == 0 ? 2000 : 1000; // sword.tscn's 2, oar.tscn's 1
		int32_t chest[3];
		memcpy(chest, facts_->pos[story::PLAYER], sizeof chest);
		chest[2] += player_chest_up;
		hits_ = 0;
		for (int i = 0; i < num_darklings_; i++) {
			darkling_body & d = darklings_[i];
			if (!d.here || d.hidden || d.dead)
				continue;
			const int32_t centre[3] = { d.pos[0], d.pos[1], d.pos[2] + metre * 3 / 4 };
			if (distance(chest, centre, false) < weapon_reach && d.life.hurt(damage))
				hits_++;
		}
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
			if (d.dead) {
				d.dead_ms += dt_ms;
				if (d.dead_ms >= 5000) // creature.gd: gone five seconds on
					d.here = false;
				continue;
			}
			d.mind.think(static_cast<int32_t>(dt_ms));
			if (!d.hidden)
				move(d, dt_ms);
		}
		for (int i = 0; i < num_darklings_; i++) {
			darkling_body & d = darklings_[i];
			if (!d.here || d.dead || d.hidden || !d.mind.attacking())
				continue;
			for (int a = story::BOB; a < story::actors; a++)
				if (alive(a) && touching(d.pos, cast_[a].pos))
					hurt(a);
		}
	}

	// One step of a darkling's body: gravity, across (unless a wall is at its chest), then onto
	// whatever floor is under it.
	void move(darkling_body & d, uint32_t dt_ms) {
		if (d.gravity)
			d.vel[2] -= static_cast<int32_t>(int64_t(gravity) * dt_ms / 1000);
		int32_t to[3] = { d.pos[0] + static_cast<int32_t>(int64_t(d.vel[0]) * dt_ms / 1000),
		                  d.pos[1] + static_cast<int32_t>(int64_t(d.vel[1]) * dt_ms / 1000),
		                  d.pos[2] + static_cast<int32_t>(int64_t(d.vel[2]) * dt_ms / 1000) };
		const int32_t chest[3] = { to[0], to[1], d.pos[2] + metre * 6 / 10 };
		d.wall = (to[0] != d.pos[0] || to[1] != d.pos[1]) && renderer::point_leaf(chest) == 0;
		if (d.wall) {
			to[0] = d.pos[0];
			to[1] = d.pos[1];
		}
		const int32_t under = floor_at(to, d.pos[2] + step_up);
		const bool was_floor = d.floor;
		// On the floor: kept on it down a step too, as a walk keeps to the ground.
		if (to[2] <= under || (was_floor && d.vel[2] <= 0 && to[2] - under < step_up)) {
			to[2] = under;
			if (d.vel[2] < 0)
				d.vel[2] = 0;
			d.floor = true;
		} else {
			d.floor = false;
		}
		memcpy(d.pos, to, sizeof d.pos);
	}

	// The highest floor under (x, y) from z down: the ground's, or the map's solid's top, a few
	// metres down at most (lower is no floor at all).
	int32_t floor_at(const int32_t p[3], int32_t z) const {
		int32_t lowest = z - 6 * metre, best = INT32_MIN;
		if (has_ground_) {
			best = ground_trace::height(floor_, p[0], p[1]);
			if (best > lowest)
				lowest = best;
		}
		const int32_t coarse = 6 << 16, fine = 1 << 16;
		int32_t q[3] = { p[0], p[1], z };
		if (renderer::point_leaf(q) == 0) // already in the solid: stand on it
			return z;
		while (q[2] - coarse > lowest) {
			q[2] -= coarse;
			if (renderer::point_leaf(q) == 0) {
				while (renderer::point_leaf(q) == 0)
					q[2] += fine;
				return q[2] > best ? q[2] : best;
			}
		}
		return best;
	}

	bool alive(int a) const {
		if (a == story::PLAYER)
			return facts_ != nullptr;
		return a > story::PLAYER && a < story::actors && cast_[a].here && !cast_[a].dead;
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
		if (a <= story::PLAYER || a >= story::actors || cast_[a].dead)
			return;
		cast_[a].life.hurt(1000);
	}
	// Nothing of the map between a and b (the ground, or its solid), at points a few units apart.
	bool clear_line(const int32_t a[3], const int32_t b[3]) const {
		const int64_t d = distance(a, b, false);
		const int n = static_cast<int>(d / (8 << 16)) + 1;
		for (int i = 1; i < n; i++) {
			const int32_t p[3] = { a[0] + static_cast<int32_t>((int64_t(b[0]) - a[0]) * i / n),
			                       a[1] + static_cast<int32_t>((int64_t(b[1]) - a[1]) * i / n),
			                       a[2] + static_cast<int32_t>((int64_t(b[2]) - a[2]) * i / n) };
			if (renderer::point_leaf(p) == 0 || (has_ground_ && p[2] < ground_trace::height(floor_, p[0], p[1])))
				return false;
		}
		return true;
	}
	// A number from lo to hi, Q14 (the darklings' randf_range).
	int32_t random_q14(int32_t lo, int32_t hi) {
		seed_ = seed_ * 1103515245u + 12345u;
		return lo + static_cast<int32_t>((seed_ >> 16) % static_cast<uint32_t>(hi - lo + 1));
	}
	static int64_t distance(const int32_t a[3], const int32_t b[3], bool flat) {
		const int64_t dx = int64_t(a[0]) - b[0], dy = int64_t(a[1]) - b[1], dz = flat ? 0 : int64_t(a[2]) - b[2];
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
	// Where the feet are at pos: on the ground, or (without one) the origin's floor.
	int32_t feet_at(const int32_t pos[3]) const {
		return has_ground_ ? ground_trace::height(floor_, pos[0], pos[1]) : pos[2] - (36 << 16);
	}
	void add_fire(const char * sheet_name, const int32_t at[3]) {
		const int sheet = sprites::sheet_of(sheet_name);
		if (sheet < 0 || num_props_ == max_props)
			return;
		prop & p = props_[num_props_++];
		p = prop {};
		p.sheet = sheet;
		memcpy(p.pos, at, sizeof p.pos);
		p.burns = true;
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
	static void turn(soldier & s, int target, uint32_t dt_ms) {
		int gap = ((target << 8) - s.yaw) & 0x3FFFF;
		if (gap >= 0x20000)
			gap -= 0x40000;
		const int64_t k = int64_t(turn_rate) * dt_ms; // of 1000
		s.yaw += k >= 1000 ? gap : static_cast<int>(gap * k / 1000);
		s.yaw &= 0x3FFFF;
	}
	static int64_t isqrt(int64_t v) {
		if (v <= 0)
			return 0;
		int64_t r = 0, bit = int64_t(1) << 62;
		while (bit > v)
			bit >>= 2;
		for (; bit; bit >>= 2) {
			if (v >= r + bit) {
				v -= r + bit;
				r = (r >> 1) + bit;
			} else {
				r >>= 1;
			}
		}
		return r;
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
	int64_t l = troupe::isqrt((d[0] >> 4) * (d[0] >> 4) + (d[1] >> 4) * (d[1] >> 4) + (d[2] >> 4) * (d[2] >> 4)) << 4;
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
	const int64_t l = troupe::isqrt(int64_t(vel[0] >> 4) * (vel[0] >> 4) + int64_t(vel[1] >> 4) * (vel[1] >> 4) +
	                                int64_t(vel[2] >> 4) * (vel[2] >> 4)) << 4;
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
	int gap = ((angle_of(dx, dy) << 8) - yaw) & 0x3FFFF;
	if (gap >= 0x20000)
		gap -= 0x40000;
	const int64_t k = int64_t(turn_rate) * dt; // of 1000: creature.gd's turn_speed
	yaw += k >= 1000 ? gap : static_cast<int>(gap * k / 1000);
	yaw &= 0x3FFFF;
}

// Across the ground at its walk (1.75 m/s, darkling.gd's).
inline void darkling_body::walk_toward_target() {
	int32_t t[3];
	world->feet_of(target, t);
	const int64_t dx = int64_t(t[0]) - pos[0], dy = int64_t(t[1]) - pos[1];
	const int64_t l = troupe::isqrt((dx >> 4) * (dx >> 4) + (dy >> 4) * (dy >> 4)) << 4;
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
	const int64_t l = troupe::isqrt((d[0] >> 4) * (d[0] >> 4) + (d[1] >> 4) * (d[1] >> 4) + (d[2] >> 4) * (d[2] >> 4)) << 4;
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

} // namespace cast
