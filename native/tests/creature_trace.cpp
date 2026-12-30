// Plays creature scenarios (native/tests/creatures/*.scenario) through the C++ that gdsub.py makes of the game's
// shared creature scripts (scripts/soldier.gd, darkling.gd, golem.gd, on creature.gd), over an actor that senses what each
// scenario says and writes down what the script has it do, and writes each scenario's trace: the one
// native/tests/creatures/*.trace holds, and that the GDScript (creature_trace.gd) writes too. ./run.sh compares them.
//
//   creature_trace out_dir scenario.scenario...
//
// A scenario's lines, places in metres and times in seconds:
//
//   creature soldier|darkling|golem   which script, first
//   someone NAME KIND x y z           someone in the world, alive, there now (KIND: creature.gd's)
//   alive NAME 0|1, attacking NAME 0|1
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
#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include <map>
#include <sstream>
#include <string>
#include <vector>

#include "darkling_gen.h"
#include "golem_gen.h"
#include "soldier_gen.h"
#include "vec.h"

namespace {

using space::vec;

int32_t thousandths(const std::string & s) { return static_cast<int32_t>(lround(atof(s.c_str()) * 1000.0)); }
std::string text_of(int32_t v) {
	char buf[32];
	snprintf(buf, sizeof buf, "%.3f", v / 1000.0);
	return buf;
}
std::string text_of(const vec & v) { return text_of(v.get_x()) + " " + text_of(v.get_y()) + " " + text_of(v.get_z()); }

// Someone, by their place in people.
struct someone {
	int n = -1;
	bool operator==(const someone & b) const { return n == b.n; }
	bool operator!=(const someone & b) const { return n != b.n; }
};
struct person {
	std::string name;
	int32_t kind;
	vec at;
	bool alive, attacking;
};

struct fake {
	using real = int32_t;
	using vec = space::vec;
	using node = someone;
	static constexpr real lit(double v) { return static_cast<real>(v * 1000 + (v < 0 ? -0.5 : 0.5)); }

	vec global_position, velocity;
	bool visible = true, on_floor = true, solid = true, weightless = false;

	std::vector<person> people;
	std::map<std::string, real> sense;
	vec ahead = vec::make(0, 0, 1000);
	std::vector<std::string> touching;
	std::vector<real> chances;
	size_t chance = 0;
	std::string did, first;

	void note(const std::string & what) { did += " " + what + ";"; }
	std::string named(node who) const { return who.n < 0 ? "nobody" : people[static_cast<size_t>(who.n)].name; }
	node known(const std::string & name) const {
		for (size_t i = 0; i < people.size(); i++)
			if (people[i].name == name)
				return { static_cast<int>(i) };
		return {};
	}
	const person & of(node who) const { return people[static_cast<size_t>(who.n)]; }

	void move(real dt) { note("move " + text_of(dt)); }
	bool on_wall() { return sense["wall"] != 0; }
	int32_t touched() { return solid ? static_cast<int32_t>(touching.size()) : 0; }
	node touched_at(int32_t i) { return known(touching[static_cast<size_t>(i)]); }
	void turn_toward(const vec & way, real rate, real dt) {
		note("turn_toward " + text_of(way) + " at " + text_of(rate) + " for " + text_of(dt));
	}
	vec facing() { return ahead; }
	bool here(node who) { return who.n >= 0 && of(who).alive; }
	node player() {
		for (size_t i = 0; i < people.size(); i++)
			if (people[i].kind == darkling::PLAYER)
				return people[i].alive ? node { static_cast<int>(i) } : node {};
		return {};
	}
	vec place_of(node who) { return who.n < 0 ? vec {} : of(who).at; }
	int32_t kind_of(node who) { return who.n < 0 ? -1 : of(who).kind; }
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
	int32_t prey() { return static_cast<int32_t>(people.size()); }
	node prey_at(int32_t i) {
		const person & p = people[static_cast<size_t>(i)];
		return p.alive && p.kind <= darkling::SOLDIER ? node { static_cast<int>(i) } : node {};
	}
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

void start(darkling::Darkling<fake> & c, const std::vector<std::string> & w) { c.start(w.size() > 1 && w[1] == "sky"); }
void start(golem::Golem<fake> & c, const std::vector<std::string> &) { c.start(); }
void start(soldier::Soldier<fake> &, const std::vector<std::string> &) {}
template <class Creature> void order(Creature &, const vec *) {}
void order(soldier::Soldier<fake> & c, const vec * to) { to ? c.walk_to(*to) : c.talk(); }

// One scenario's lines after its first, on c; false if one can't be read.
template <class Creature> bool play(Creature & c, const char * const * states, std::istream & in, const char * path, FILE * out) {
	std::string line;
	while (std::getline(in, line)) {
		std::istringstream words(line);
		std::vector<std::string> w;
		for (std::string s; words >> s;)
			w.push_back(s);
		if (w.empty() || w[0][0] == '#')
			continue;
		auto vec_at = [&](size_t i) { return vec::make(thousandths(w.at(i)), thousandths(w.at(i + 1)), thousandths(w.at(i + 2))); };
		const std::string & what = w[0];
		std::string said;
		if (what == "start") {
			start(c, w);
		} else if (what == "walk_to") {
			const vec to = vec_at(1);
			order(c, &to);
		} else if (what == "talk") {
			order(c, nullptr);
		} else if (what == "tick") {
			c.tick(thousandths(w.at(1)));
		} else if (what == "hit") {
			said = c.take_damage(thousandths(w.at(1)), c.known(w.at(2))) ? " -> 1" : " -> 0";
		} else {
			if (what == "someone") {
				int32_t kind = 0;
				while (w.at(2) != darkling::Kind_names[kind])
					kind++;
				const person p { w[1], kind, vec_at(3), true, false };
				if (c.known(p.name).n < 0)
					c.people.push_back(p);
				else
					c.people[static_cast<size_t>(c.known(p.name).n)] = p;
			} else if (what == "alive" || what == "attacking") {
				person & p = c.people.at(static_cast<size_t>(c.known(w.at(1)).n));
				(what == "alive" ? p.alive : p.attacking) = w.at(2) == "1";
			} else if (what == "at") {
				c.global_position = vec_at(1);
			} else if (what == "facing") {
				c.ahead = vec_at(1);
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
				fprintf(stderr, "creature_trace: %s: can't read: %s\n", path, line.c_str());
				return false;
			}
			continue;
		}
		fprintf(out, "%s%s:%s | %s at %s v %s health %s target %s%s%s%s%s%s\n", what.c_str(), said.c_str(),
		        c.did.empty() ? " -" : c.did.c_str(), states[c.doing], text_of(c.global_position).c_str(), text_of(c.velocity).c_str(),
		        text_of(c.health).c_str(), c.named(c.target).c_str(), c.attacking() ? " attacking" : "", c.is_dead ? " dead" : "",
		        c.visible ? "" : " hidden", c.solid ? "" : " not solid", c.weightless ? " weightless" : "");
		c.did.clear();
	}
	return true;
}

bool play(const char * path, FILE * out) {
	FILE * f = fopen(path, "r");
	if (!f) {
		perror(path);
		return false;
	}
	std::string all;
	for (int c; (c = fgetc(f)) != EOF;)
		all += static_cast<char>(c);
	fclose(f);
	std::istringstream in(all);
	std::string line;
	while (std::getline(in, line)) {
		if (line == "creature soldier") {
			soldier::Soldier<fake> c;
			return play(c, soldier::State_names, in, path, out);
		}
		if (line == "creature darkling") {
			darkling::Darkling<fake> c;
			return play(c, darkling::State_names, in, path, out);
		}
		if (line == "creature golem") {
			golem::Golem<fake> c;
			return play(c, golem::State_names, in, path, out);
		}
	}
	fprintf(stderr, "creature_trace: %s: no creature\n", path);
	return false;
}

} // namespace

int main(int argc, char ** argv) {
	if (argc < 3) {
		fprintf(stderr, "usage: creature_trace out_dir scenario.scenario...\n");
		return 2;
	}
	for (int i = 2; i < argc; i++) {
		std::string name = argv[i];
		name = name.substr(name.find_last_of('/') + 1);
		name = std::string(argv[1]) + "/" + name.substr(0, name.rfind('.')) + ".trace";
		FILE * out = fopen(name.c_str(), "w");
		if (!out || !play(argv[i], out))
			return 2;
		fclose(out);
	}
	return 0;
}
