// What a map's things do on a native build: the story's soldiers (Bob, Jeff and Fred on the
// island), where the map puts them, the story's commands carried out (walking to its points,
// turning, speaking) and what the story sees of them; and its props, which stand where the map
// puts them (the lifeboat and the weapons, which fall into place in the game, on the ground), and
// its fires (its wanderyn_effect fires, and each wall torch's own), which burn. All are drawn as
// sprites. The game's scripts/soldier.gd, story_manager.gd and level_loader.gd do
// this in Godot; this is the same as far as a demo needs. Soldiers walk straight to a point over
// the island's ground (no physics: nothing stops them), and a line is a caption shown for as long
// as the game's recording of it plays. The portal shows when the story says.
#pragma once
#include <stdint.h>
#include <string.h>

#include "angle.h"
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

struct prop {
	int sheet = -1;
	int32_t pos[3] {}; // Q16 map units: where its origin stands
	int yaw = 0; // 1024 to a turn: its sprite's row 0
	bool shown = true;
	bool portal = false; // shown when the story says
	bool burns = false; // a fire: its frames loop, each fire at its own place in them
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
};

class troupe {
public:
	// The map's soldiers and props (a map without any has none), on its ground.
	void enter(const uint8_t * blob) {
		for (soldier & s : cast_)
			s = soldier {};
		num_props_ = 0;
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
				s.sheet = sprites::sheet_of(t[i].name);
				memcpy(s.pos, t[i].pos, sizeof s.pos);
				s.pos[2] = feet_at(s.pos);
				s.yaw = yaw << 8;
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

	// Anything to draw: the renderer then keeps depth even without ground (render.h's keep_depth).
	bool has_sprites() const {
		for (int a = story::BOB; a < story::actors; a++)
			if (cast_[a].here && cast_[a].sheet >= 0)
				return true;
		return num_props_ > 0;
	}

	// What the story sees: the soldiers there, where, and who is speaking.
	void report(story::facts<int32_t> & f) const {
		f.voice_waiting = false;
		for (int a = story::BOB; a < story::actors; a++) {
			const soldier & s = cast_[a];
			f.present[a] = s.here;
			f.speaking[a] = s.here && s.speak_ms > 0;
			f.voice_waiting |= f.speaking[a];
			memcpy(f.pos[a], s.pos, sizeof s.pos);
		}
	}

	// A command of the story's for a soldier; the rest are the game's.
	void obey(const story::command & c) {
		if (c.who < story::BOB || c.who >= story::actors || !cast_[c.who].here)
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
		for (int a = story::BOB; a < story::actors; a++) {
			soldier & s = cast_[a];
			if (!s.here)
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

	// The most sprites visible() gives: every soldier and prop.
	static constexpr int max_visible = story::actors + max_props;

	// The soldiers' and props' sprites as seen from eye, the farthest first, into out (room for
	// max_visible): what the platform draws with the frame (platform.h's sprites_ahead). Returns how
	// many.
	int visible(const int32_t eye[3], sprites::item * out) const {
		struct item {
			int sheet, column, yaw;
			const int32_t * pos;
			int64_t dist;
		} items[max_visible];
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
			if (s.here && s.sheet >= 0)
				add(s.sheet, sprites::column_of(s.sheet, s.anim, s.anim_ms), s.yaw >> 8, s.pos);
		}
		for (int i = 0; i < num_props_; i++)
			if (props_[i].shown) // each fire 211 ms on from the one before, so they don't flicker as one
				add(props_[i].sheet, props_[i].burns ? sprites::column_of(props_[i].sheet, sprites::idle, clock_ms_ + 211 * i) : 0,
				    props_[i].yaw, props_[i].pos);
		for (int i = 0; i < n; i++) {
			sprites::item & o = out[i];
			o.sheet = items[i].sheet;
			o.column = items[i].column;
			o.dir = sprites::dir_of(items[i].yaw, items[i].pos, eye);
			memcpy(o.feet, items[i].pos, sizeof o.feet);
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
	soldier cast_[story::actors];
	prop props_[max_props];
	int num_props_ = 0;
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

} // namespace cast
