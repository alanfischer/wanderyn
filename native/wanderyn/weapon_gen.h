// Made by lite-godot's tools/gdsub.py from scripts/weapon.gd, whose host is addons/lite/thing.gd: edit
// those, not this. gdsub.py --check says whether it is up to date.
//
// A weapon: lies where it is till the player comes within reach, who then holds it, throwing down what they held; and
// used, swings and hurts whoever is near, or shoots. One copy for every build, as creature.gd: Godot runs this
// file as it is, and the GBA and the calculator its C++ (native/wanderyn/weapon_gen.h). How it looks and sounds in
// Godot is weapon_look.gd's. Metres and seconds.
#pragma once
#include <stdint.h>

namespace weapon {

enum Make : uint8_t {
	OAR = 0,
	SWORD = 1,
	CROSSBOW = 2,
};
constexpr int Make_size = 3;
constexpr const char * Make_names[] = { "OAR", "SWORD", "CROSSBOW" };

template <typename Host> struct Weapon : Host {
	using real = typename Host::real;
	using vec = typename Host::vec;
	using node = typename Host::node;
	using Host::Host;

	static constexpr real OAR_DAMAGE = Host::lit(1.0);
	static constexpr real SWORD_DAMAGE = Host::lit(2.0);
	static constexpr real SWING_TIME = Host::lit(0.725); // the oar's and the sword's attack animation: the next use waits for its end
	static constexpr real SHOT_TIME = Host::lit(0.483); // the crossbow's fire animation
	static constexpr real BLOW_REACH = Host::lit(1.5); // 60 of the original's units * 0.025: from the holder's chest to a body's middle
	static constexpr vec CHEST = vec::make(Host::lit(0.0), Host::lit(1.5), Host::lit(0.0));
	static constexpr vec MIDDLE = vec::make(Host::lit(0.0), Host::lit(0.75), Host::lit(0.0));
	static constexpr real GRAB_REACH = Host::lit(1.6); // 1.2 from the side of whoever takes it, who is 0.4 round
	static constexpr real GRAB_LOW = Host::lit(0.4); // to the nearest of them between here and there, over their feet
	static constexpr real GRAB_HIGH = Host::lit(1.4);
	static constexpr real RETAKE = Host::lit(1.0); // let go, it can't be taken again for this long
	static constexpr real THROW_SPEED = Host::lit(5.0);
	static constexpr real DAMP = Host::lit(2.0); // of its speed it loses this share a second, thrown
	static constexpr vec HELD_AT = vec::make(Host::lit(0.3), -Host::lit(0.3), -Host::lit(0.5)); // from its holder's eye, as they look: to the right, down and ahead

	Make make = Make::OAR;
	real damage = Host::lit(0.0);
	real use_time = Host::lit(0.0); // how long a use lasts
	bool shoots = false; // and hits nobody itself
	bool held = false;
	node holder = node {};
	bool near = false; // the player is within reach, and was offered it as they came
	real retake_wait = Host::lit(0.0);
	real use_left = Host::lit(0.0); // of the use under way

	// Made what it is, once make is set.
	void start() {
		switch (make) {
		case Make::OAR: {
			damage = OAR_DAMAGE;
			use_time = SWING_TIME;
			break;
		}
		case Make::SWORD: {
			damage = SWORD_DAMAGE;
			use_time = SWING_TIME;
			break;
		}
		case Make::CROSSBOW: {
			use_time = SHOT_TIME;
			shoots = true;
			break;
		}
		default:
			break;
		}
	}

	void tick(real dt) {
		if (retake_wait > Host::lit(0.0)) {
			retake_wait -= dt;
		}
		if (use_left > Host::lit(0.0)) {
			use_left -= dt;
			if (use_left <= Host::lit(0.0)) {
				this->rest();
			}
		}
		if (!held) {
			look_for_taker();
		}
	}

	// Offers itself as the player comes within reach, not while they stay there: thrown at their feet, it is taken again
	// only once they have left it.
	void look_for_taker() {
		node who = this->player();
		bool reached = this->here(who) && within_reach(who);
		if (reached && !near && retake_wait <= Host::lit(0.0)) {
			this->offer(who);
		}
		near = reached;
	}

	bool within_reach(node who) {
		vec way = this->place() - this->place_of(who);
		real up = way.get_y();
		if (up < GRAB_LOW) {
			up = GRAB_LOW;
		} else if (up > GRAB_HIGH) {
			up = GRAB_HIGH;
		}
		return way.distance_to(vec::make(Host::lit(0.0), up, Host::lit(0.0))) < GRAB_REACH;
	}

	void take(node who) {
		held = true;
		holder = who;
		this->taken();
	}

	// Thrown the way its holder faces, ahead (a metre long).
	void let_go(vec ahead) {
		held = false;
		holder = node {};
		near = true;
		retake_wait = RETAKE;
		this->thrown(ahead * THROW_SPEED);
	}

	// The holder uses it: a swing and its blow, or a shot from there along aim, unless one is under way.
	void use(vec from, vec aim) {
		if (!held || use_left > Host::lit(0.0)) {
			return;
		}
		use_left = use_time;
		this->swing();
		if (shoots) {
			this->shoot(from, aim);
		} else {
			blow();
		}
	}

	// Everyone near enough to the holder is hurt.
	void blow() {
		vec from = this->place_of(holder) + CHEST;
		bool landed = false;
		int32_t count = this->others();
		for (int32_t i = 0, i_end = count; i < i_end; ++i) {
			node who = this->other(i);
			if (this->in_open(who) && from.distance_to(this->place_of(who) + MIDDLE) < BLOW_REACH) {
				this->hurt(who, damage, holder);
				landed = true;
			}
		}
		if (landed) {
			this->thud();
		}
	}
};

} // namespace weapon
