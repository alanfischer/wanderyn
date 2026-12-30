// Plays weapon and bolt scenarios (native/tests/things/*.scenario) through the C++ that gdsub.py makes of the game's
// shared scripts (scripts/weapon.gd, bolt.gd), over a thing that senses what each scenario says and writes down what
// the script has it do, and writes each scenario's trace: the one native/tests/things/*.trace holds, and that the
// GDScript (thing_trace.gd) writes too. ./run.sh compares them.
//
//   thing_trace out_dir scenario.scenario...
//
// A scenario's lines, beside trace.h's:
//
//   weapon OAR|SWORD|CROSSBOW, or bolt   which script, first
//   at x y z                          where the thing is
//
// and what gets a line in the trace: "tick N"; a weapon's "take NAME", "let_go x y z" (ahead) and "use" (from 1 2 3, along
// -z); a bolt's "fire x y z x y z NAME" (from, aim, whose) and "met NAME" (nobody: a wall).
#include "bolt_gen.h"
#include "trace.h"
#include "weapon_gen.h"

namespace {

using trace::text_of;
using trace::vec_at;
using trace::words;

struct fake : trace::stand_in {
	vec at;

	vec place() const { return at; }
	// The player isn't an actor: nothing here hits them.
	bool in_open(node who) { return here(who) && of(who).open && kind_of(who) != darkling::PLAYER; }
	void hurt(node who, real amount, node by) { note("hurt " + named(who) + " " + text_of(amount) + " by " + named(by)); }

	// What the scripts leave abstract.
	void offer(node who) { note("offer " + named(who)); }
	void taken() { note("taken"); }
	void thrown(const vec & velocity) { note("thrown " + text_of(velocity)); }
	void swing() { note("swing"); }
	void rest() { note("rest"); }
	void thud() { note("thud"); }
	void shoot(const vec & from, const vec & aim) { note("shoot " + text_of(from) + " along " + text_of(aim)); }
	void launch(const vec & from, const vec & velocity) { note("launch " + text_of(from) + " at " + text_of(velocity)); }
	void vanish() { note("vanish"); }
	void burst_open() { note("burst"); }
};

bool own(weapon::Weapon<fake> & t, const words & w) {
	if (w[0] == "take")
		t.take(t.known(w.at(1)));
	else if (w[0] == "let_go")
		t.let_go(vec_at(w, 1));
	else if (w[0] == "use")
		t.use(space::vec::make(1000, 2000, 3000), space::vec::make(0, 0, -1000));
	else
		return false;
	return true;
}
std::string state(const weapon::Weapon<fake> & t) {
	return (t.held ? "held by " + t.named(t.holder) : "lying") + (t.near ? " near" : "") + (t.use_left > 0 ? " in use" : "");
}
bool own(bolt::Bolt<fake> & t, const words & w) {
	if (w[0] == "fire")
		t.fire(vec_at(w, 1), vec_at(w, 4), t.known(w.at(7)));
	else if (w[0] == "met")
		t.met(t.known(w.at(1)));
	else
		return false;
	return true;
}
std::string state(const bolt::Bolt<fake> & t) { return t.in_flight ? "flying" : "spent"; }

template <class Thing> bool play(Thing & t, std::istream & in, FILE * out) {
	auto sets = [](Thing & a, const words & w) {
		if (w[0] == "at")
			a.at = vec_at(w, 1);
		return w[0] == "at";
	};
	auto does = [](Thing & a, const words & w, std::string &) {
		if (w[0] != "tick")
			return own(a, w);
		a.tick(trace::thousandths(w.at(1)));
		return true;
	};
	return trace::play(t, in, out, sets, does, [](const Thing & a) { return state(a); });
}

} // namespace

int main(int argc, char ** argv) {
	return trace::main(argc, argv, [](const words & w, std::istream & in, FILE * out) {
		if (w[0] == "bolt") {
			bolt::Bolt<fake> t;
			return play(t, in, out);
		}
		for (int i = 0; w[0] == "weapon" && i < 3; i++)
			if (w.at(1) == weapon::Make_names[i]) {
				weapon::Weapon<fake> t;
				t.make = static_cast<weapon::Make>(i);
				t.start();
				return play(t, in, out);
			}
		return false;
	});
}
