// Plays creature scenarios (native/tests/creatures/*.scenario) through the C++ that gdsub.py makes of the game's
// shared creature scripts (scripts/soldier.gd, darkling.gd, golem.gd, on creature.gd), over an actor that senses what each
// scenario says and writes down what the script has it do, and writes each scenario's trace: the one
// native/tests/creatures/*.trace holds, and that the GDScript (creature_trace.gd) writes too. ./run.sh compares them.
//
//   creature_trace out_dir scenario.scenario...
//
// A scenario's lines, beside trace.h's:
//
//   creature soldier|darkling|golem   which script, first
//   at x y z, facing x y z, floor 0|1   the creature's own
//   sense wall|sees|over|time|speaking N   against a wall; whether lines are clear; the animation over, and its
//                                     time; the soldier's is_speaking()
//   touching NAME...                  whom it stands against
//   random N...                       what random() gives, in turn
//   first NAME                        the darkling's first_target()
//   target NAME                       whom it is after
//
// and what gets a line in the trace: "start [sky|ground]", "tick N", "hit N NAME" (take_damage()),
// and the soldier's "walk_to x y z" and "talk".
// The creature moves only as "at" says: move() is written down.
#include <map>

#include "golem_gen.h"
#include "soldier_gen.h"
#include "trace.h"

namespace {

using space::vec;
using trace::text_of;
using trace::thousandths;
using trace::vec_at;
using trace::words;

struct fake : trace::stand_in {
	vec global_position, velocity;
	bool visible = true, on_floor = true, solid = true, weightless = false;

	std::map<std::string, real> sense;
	vec ahead = vec::make(0, 0, 1000);
	std::vector<std::string> touching;
	std::vector<real> chances;
	size_t chance = 0;
	std::string first;

	void move(real dt) { note("move " + text_of(dt)); }
	bool on_wall() { return sense["wall"] != 0; }
	int32_t touched() { return solid ? static_cast<int32_t>(touching.size()) : 0; }
	node touched_at(int32_t i) { return known(touching[static_cast<size_t>(i)]); }
	void turn_toward(const vec & way, real rate, real dt) {
		note("turn_toward " + text_of(way) + " at " + text_of(rate) + " for " + text_of(dt));
	}
	vec facing() { return ahead; }
	bool attacks(node who) { return of(who).attacking; }
	void hurt(node who, real amount) { note("hurt " + named(who) + " " + text_of(amount)); }
	bool clear_line(const vec &, const vec &) { return sense["sees"] != 0; }
	void animate(int32_t a) { note(std::string("animate ") + darkling::Anim_names[a]); }
	void animate_once(int32_t a) { note(std::string("animate_once ") + darkling::Anim_names[a]); }
	bool animation_over() { return sense["over"] != 0; }
	real animation_time() { return sense["time"]; }
	void leave() { note("leave"); }
	static vec flat(const vec & v) { return { v.x, 0, v.z }; }
	real random(real from, real) { return chances.empty() ? from : chances[chance++ % chances.size()]; }

	// What the scripts leave abstract.
	node first_target() { return here(known(first)) ? known(first) : node {}; }
	void become_meteor() { note("become_meteor"); }
	void crash() { note("crash"); }
	void swing() { note("swing"); }
	void roar() { note("roar"); }
	void launch_rock(const vec & from, const vec & velocity) { note("launch_rock " + text_of(from) + " at " + text_of(velocity)); }
	bool is_speaking() { return sense["speaking"] != 0; }
	void attend(real dt) { note("attend " + text_of(dt)); }
	void pained() { note("pained"); }
	void died() { note("died"); }
};

void start(darkling::Darkling<fake> & c, const words & w) { c.start(w.size() > 1 && w[1] == "sky"); }
void start(golem::Golem<fake> & c, const words &) { c.start(); }
void start(soldier::Soldier<fake> &, const words &) {}
template <class Creature> void order(Creature &, const vec *) {}
void order(soldier::Soldier<fake> & c, const vec * to) { to ? c.walk_to(*to) : c.talk(); }

template <class Creature> bool sets(Creature & c, const words & w) {
	const std::string & what = w[0];
	if (what == "at") {
		c.global_position = vec_at(w, 1);
	} else if (what == "facing") {
		c.ahead = vec_at(w, 1);
	} else if (what == "floor") {
		c.on_floor = w.at(1) == "1";
	} else if (what == "sense") {
		c.sense[w.at(1)] = thousandths(w.at(2));
	} else if (what == "touching") {
		c.touching.assign(w.begin() + 1, w.end());
	} else if (what == "random") {
		c.chances.clear();
		c.chance = 0;
		for (size_t i = 1; i < w.size(); i++)
			c.chances.push_back(thousandths(w[i]));
	} else if (what == "first") {
		c.first = w.at(1);
	} else if (what == "target") {
		c.target = c.known(w.at(1));
	} else {
		return false;
	}
	return true;
}

template <class Creature> bool does(Creature & c, const words & w, std::string & said) {
	const std::string & what = w[0];
	if (what == "start") {
		start(c, w);
	} else if (what == "walk_to") {
		const space::vec to = vec_at(w, 1);
		order(c, &to);
	} else if (what == "talk") {
		order(c, nullptr);
	} else if (what == "tick") {
		c.tick(thousandths(w.at(1)));
	} else if (what == "hit") {
		said = c.take_damage(thousandths(w.at(1)), c.known(w.at(2))) ? " -> 1" : " -> 0";
	} else {
		return false;
	}
	return true;
}

template <class Creature> bool play(const char * const * states, std::istream & in, FILE * out) {
	Creature c;
	return trace::play(c, in, out, sets<Creature>, does<Creature>, [&](Creature & a) {
		return std::string(states[a.doing]) + " at " + text_of(a.global_position) + " v " + text_of(a.velocity) + " health " +
		       text_of(a.health) + " target " + a.named(a.target) + (a.attacking() ? " attacking" : "") + (a.is_dead ? " dead" : "") +
		       (a.visible ? "" : " hidden") + (a.solid ? "" : " not solid") + (a.weightless ? " weightless" : "");
	});
}

} // namespace

int main(int argc, char ** argv) {
	return trace::main(argc, argv, [](const words & w, std::istream & in, FILE * out) {
		if (w.size() != 2 || w[0] != "creature")
			return false;
		return w[1] == "soldier"    ? play<soldier::Soldier<fake>>(soldier::State_names, in, out)
		       : w[1] == "darkling" ? play<darkling::Darkling<fake>>(darkling::State_names, in, out)
		       : w[1] == "golem"    ? play<golem::Golem<fake>>(golem::State_names, in, out)
		                            : false;
	});
}
