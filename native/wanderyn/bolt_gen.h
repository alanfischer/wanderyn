// Made by lite-godot's tools/gdsub.py from scripts/bolt.gd, whose host is addons/lite/thing.gd: edit
// those, not this. gdsub.py --check says whether it is up to date.
//
// A crossbow's bolt: it flies straight from the bow, and bursts on the first thing it meets, hurting whoever it struck and
// whoever stands by. One copy for every build, as creature.gd: Godot runs this file as it is, and the GBA and
// the calculator its C++ (native/wanderyn/bolt_gen.h). How it looks and sounds in Godot is bolt_look.gd's. Based on the
// original's crossbow. Metres and seconds.
#pragma once
#include <stdint.h>

namespace bolt {

template <typename Host> struct Bolt : Host {
	using real = typename Host::real;
	using vec = typename Host::vec;
	using node = typename Host::node;
	using Host::Host;

	static constexpr real SPEED = Host::lit(25.0); // 200 of the original's units * 0.125
	static constexpr real DAMAGE = Host::lit(4.0);
	static constexpr real SPLASH = Host::lit(0.8); // the original's box, 32 of its units * 0.025
	static constexpr real MUZZLE = Host::lit(0.1); // it starts this far ahead, clear of the bow
	static constexpr real LIFE = Host::lit(5.0); // and flies no longer than this

	bool in_flight = false;
	real age = Host::lit(0.0);
	node shooter = node {}; // it passes them by

	// Shot from a place, the way aim points (a metre long).
	void fire(vec from, vec aim, node by) {
		shooter = by;
		in_flight = true;
		age = Host::lit(0.0);
		this->launch(from + aim * MUZZLE, aim * SPEED);
	}

	void tick(real dt) {
		if (!in_flight) {
			return;
		}
		age += dt;
		if (age >= LIFE) {
			in_flight = false;
			this->vanish();
		}
	}

	// It met someone, or a wall or the ground (which are nobody to hurt).
	void met(node whom) {
		if (!in_flight) {
			return;
		}
		in_flight = false;
		int32_t count = this->others();
		for (int32_t i = 0, i_end = count; i < i_end; ++i) {
			node who = this->other(i);
			if (this->in_open(who) && (who == whom || this->place_of(who).distance_to(this->place()) <= SPLASH)) {
				this->hurt(who, DAMAGE, shooter);
			}
		}
		this->burst_open();
	}
};

} // namespace bolt
