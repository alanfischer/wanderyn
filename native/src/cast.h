// The story's soldiers on a native build (Bob, Jeff and Fred on the island): where the map puts
// them, the story's commands carried out (walking to its points, turning, speaking), what the
// story sees of them, and their sprites. The game's scripts/soldier.gd and story_manager.gd do
// this in Godot; this is the same as far as a demo needs. Soldiers walk straight to a point over
// the island's ground (no physics: nothing stops them), and a line is a caption shown for as long
// as the game's recording of it plays.
#pragma once
#include <stdint.h>
#include <string.h>

#include "angle.h"
#include "ground_trace.h"
#include "map.h"
#include "sprites.h"
#include "story.h"

namespace cast {

constexpr int32_t metre = 40 << 16; // Q16 map units
constexpr int32_t walk_speed = metre * 13 / 8, run_speed = metre * 19 / 4; // a second: soldier.gd's
constexpr int32_t arrive = metre; // soldier.gd's target_distance: stops this near a point
constexpr int turn_rate = 5; // soldier.gd's turn_speed: the yaw closes this much of the gap a second

// How long each recorded line lasts, ms (assets/voices/<name>Line<n>.ogg), from line 1.
inline uint32_t line_ms(story::actor who, int line) {
	static constexpr uint16_t bob[] = { 15900, 11300, 1600 };
	static constexpr uint16_t jeff[] = { 3800, 6500, 7000, 7000, 2600, 5500, 1900 };
	static constexpr uint16_t fred[] = { 1500, 3500, 1000, 1000 };
	const uint16_t * t = who == story::bob ? bob : who == story::jeff ? jeff : fred;
	const int n = who == story::bob ? 3 : who == story::jeff ? 7 : 4;
	return line >= 1 && line <= n ? t[line - 1] : 2000;
}

struct soldier {
	bool here = false;
	int sheet = -1;
	int32_t pos[3] {}; // the feet, Q16 map units
	int yaw = 0; // 1024 to a turn, Q8 (yaw >> 8 is the renderer's)
	story::point going = story::no_point;
	story::actor facing = story::nobody; // turns to them while standing
	uint8_t line = 0; // speaking it while speak_ms is left
	uint32_t speak_ms = 0, anim_ms = 0;
	sprites::anim anim = sprites::idle;
};

class troupe {
public:
	// The map's soldiers (a map without any has none), on its ground.
	void enter(const uint8_t * blob) {
		for (soldier & s : cast_)
			s = soldier {};
		const map::ground * g = map::ground_of(blob);
		has_ground_ = g != nullptr;
		if (g)
			floor_ = ground_trace::field_of(*g, 0);
		int n;
		const map::actor * a = map::actors(blob, n);
		for (int i = 0; i < n; i++) {
			const story::actor who = who_of(a[i].name);
			if (who == story::nobody)
				continue;
			soldier & s = cast_[who];
			s.here = true;
			s.sheet = sprites::sheet_of(a[i].name);
			memcpy(s.pos, a[i].pos, sizeof s.pos);
			s.pos[2] = feet_at(s.pos);
			s.yaw = a[i].yaw << 8;
		}
	}

	// What the story sees: the soldiers there, where, and who is speaking.
	void report(story::facts<int32_t> & f) const {
		f.voice_waiting = false;
		for (int a = story::bob; a < story::actors; a++) {
			const soldier & s = cast_[a];
			f.present[a] = s.here;
			f.speaking[a] = s.here && s.speak_ms > 0;
			f.voice_waiting |= f.speaking[a];
			memcpy(f.pos[a], s.pos, sizeof s.pos);
		}
	}

	// A command of the story's for a soldier; the rest are the game's.
	void obey(const story::command & c) {
		if (c.who < story::bob || c.who >= story::actors || !cast_[c.who].here)
			return;
		soldier & s = cast_[c.who];
		switch (c.what) {
		case story::act::face:
			s.facing = static_cast<story::actor>(c.target);
			break;
		case story::act::say:
			s.line = c.arg;
			s.speak_ms = line_ms(static_cast<story::actor>(c.who), c.arg);
			s.facing = static_cast<story::actor>(c.target);
			break;
		case story::act::walk:
			s.going = static_cast<story::point>(c.arg);
			s.facing = story::nobody;
			break;
		default:
			break;
		}
	}

	// dt_ms on: walking, turning, speaking, animating. f: where everyone and every point is.
	void step(uint32_t dt_ms, const story::facts<int32_t> & f) {
		for (int a = story::bob; a < story::actors; a++) {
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

	// The soldiers' sprites over the renderer's last frame, on the screen, the farthest first.
	void draw(const sprites::screen & to, const int32_t eye[3]) const {
		int order[story::actors], n = 0;
		int64_t dist[story::actors];
		for (int a = story::bob; a < story::actors; a++) {
			const soldier & s = cast_[a];
			if (!s.here || s.sheet < 0)
				continue;
			const int64_t dx = int64_t(s.pos[0]) - eye[0], dy = int64_t(s.pos[1]) - eye[1];
			dist[a] = (dx >> 8) * (dx >> 8) + (dy >> 8) * (dy >> 8);
			int i = n++;
			for (; i > 0 && dist[order[i - 1]] < dist[a]; i--)
				order[i] = order[i - 1];
			order[i] = a;
		}
		for (int i = 0; i < n; i++) {
			const soldier & s = cast_[order[i]];
			sprites::draw(to, s.sheet, sprites::column_of(s.sheet, s.anim, s.anim_ms), sprites::dir_of(s.yaw >> 8, s.pos, eye), s.pos);
		}
	}

	// "BOB: LINE 2" while someone speaks, else null.
	const char * caption(char * out) const {
		static const char * const names[] = { "", "BOB", "JEFF", "FRED" };
		for (int a = story::bob; a < story::actors; a++) {
			const soldier & s = cast_[a];
			if (s.here && s.speak_ms) {
				char * p = out;
				for (const char * c = names[a]; *c;)
					*p++ = *c++;
				memcpy(p, ": LINE ", 7);
				p += 7;
				*p++ = static_cast<char>('0' + s.line % 10);
				*p = 0;
				return out;
			}
		}
		return nullptr;
	}

	const soldier & operator[](story::actor a) const { return cast_[a]; }

private:
	soldier cast_[story::actors];
	bool has_ground_ = false;
	ground_trace::field floor_ {};

	static story::actor who_of(const char * name) {
		return strcmp(name, "Bob") == 0 ? story::bob : strcmp(name, "Jeff") == 0 ? story::jeff
		     : strcmp(name, "Fred") == 0 ? story::fred : story::nobody;
	}
	// Where the feet are at pos: on the ground, or (without one) the origin's floor.
	int32_t feet_at(const int32_t pos[3]) const {
		return has_ground_ ? ground_trace::height(floor_, pos[0], pos[1]) : pos[2] - (36 << 16);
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
