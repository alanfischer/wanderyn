// Made by lite-godot's tools/gdsub.py from scripts/brains/pickup_brain.gd, whose host is scripts/brains/pickup_brain_host.gd: edit
// those, not this. gdsub.py --check says whether it is up to date.
//
// When something lying in the world can be picked up: Wanderyn's oar, sword and crossbow, and
// the same rule for any pickup a game has (Wizardwars' spellbooks, mana and health). One copy
// for every build: Godot runs this file as it is (scripts/item.gd), and the calculator runs the
// C++ extern/lite-godot/tools/gdsub.py makes of it (native/wanderyn/pickup_gen.h).
//
// It only decides. Its host (pickup_brain_host.gd, and the C++ gdsub writes from it) is the
// pickup's body: whoever touched it, whether they take it (what taking it means is the game's:
// held as a weapon, a spell learnt, mana poured), and showing or hiding it.
//
// The game calls touched() when someone touches it (as they come into reach, or every so often
// while they stay there, as the game likes), dropped() when whoever held it lets it go, and
// think() with the time since the last. Times are seconds.
#pragma once
#include <stdint.h>

namespace pickup {

template <typename Host> struct PickupBrain : Host {
	using real = typename Host::real;
	using Host::Host;

	static constexpr real RETAKE = Host::lit(1.0); // a dropped pickup can't be taken again for this long (Item.dropped)

	bool available = true; // lying there to be taken
	real retake_wait = Host::lit(0.0);
	real respawn_wait = Host::lit(0.0);

	void think(real dt) {
		if (retake_wait > Host::lit(0.0)) {
			retake_wait -= dt;
		}
		if (!available && respawn_wait > Host::lit(0.0)) {
			respawn_wait -= dt;
			if (respawn_wait <= Host::lit(0.0)) {
				available = true;
				this->reappear();
			}
		}
	}

	// Someone touched it. Theirs if it is there to be taken, they are alive and they take it (a
	// pickup they have no room for stays for someone who has); then it is gone, back in its
	// respawn time if it has one. True if they took it.
	bool touched() {
		if (!available || retake_wait > Host::lit(0.0)) {
			return false;
		}
		if (!this->toucher_alive()) {
			return false;
		}
		if (!this->give()) {
			return false;
		}
		taken();
		return true;
	}

	// Taken another way than by a touch (a weapon carried from the last level).
	void taken() {
		available = false;
		this->disappear();
		respawn_wait = this->respawn_time();
	}

	// Let go of by whoever held it, back in the world.
	void dropped() {
		available = true;
		retake_wait = RETAKE;
	}
};

// The host, as scripts/brains/pickup_brain_host.gd: each function hands on to the body
// by the same name. The script's floats are thousandths here: metres as millimetres,
// seconds as milliseconds.
template <typename Body> struct host {
	using real = int32_t;
	static constexpr real lit(double v) { return static_cast<real>(v * 1000 + (v < 0 ? -0.5 : 0.5)); }

	Body * body = nullptr;

protected:
	bool toucher_alive() { return body->toucher_alive(); }
	bool give() { return body->give(); }
	real respawn_time() { return body->respawn_time(); }
	void disappear() { body->disappear(); }
	void reappear() { body->reappear(); }
};

// The script on a body: PickupBrain<host<Body>>.
template <typename Body> using brain = PickupBrain<host<Body>>;

} // namespace pickup
