// What creature_trace.cpp and thing_trace.cpp share: who there is in a scenario, what is written down, and the reading of
// one. trace.gd and shared_project/addons/lite/stand_in.gd are the same for the GDScript.
//
// A scenario's lines, places in metres and times in seconds. First what it plays, then in both:
//
//   someone NAME KIND x y z           someone in the world, alive, there now (KIND: creature.gd's)
//   alive NAME 0|1, attacking NAME 0|1, open NAME 0|1   open: solid, not in hiding
//
// and each program's own. Those that have the script do something get a line in the trace: what it did, and how it is after.
#pragma once
#include <math.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>

#include <fstream>
#include <sstream>
#include <string>
#include <vector>

#include "darkling_gen.h" // for creature.gd's Kind
#include "vec.h"

namespace trace {

using space::vec;
using words = std::vector<std::string>;

inline int32_t thousandths(const std::string & s) { return static_cast<int32_t>(lround(atof(s.c_str()) * 1000.0)); }
inline std::string text_of(int32_t v) {
	char buf[32];
	snprintf(buf, sizeof buf, "%.3f", v / 1000.0);
	return buf;
}
inline std::string text_of(const vec & v) { return text_of(v.get_x()) + " " + text_of(v.get_y()) + " " + text_of(v.get_z()); }
inline vec vec_at(const words & w, size_t i) { return vec::make(thousandths(w.at(i)), thousandths(w.at(i + 1)), thousandths(w.at(i + 2))); }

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
	bool alive, attacking, open;
};

// In place of lite-godot's onlooker: it senses what a scenario says it does, and writes down what the script has it do.
struct stand_in {
	using real = int32_t;
	using vec = space::vec;
	using node = someone;
	static constexpr real lit(double v) { return static_cast<real>(v * 1000 + (v < 0 ? -0.5 : 0.5)); }

	std::vector<person> people;
	std::string did;

	void note(const std::string & what) { did += " " + what + ";"; }
	std::string named(node who) const { return who.n < 0 ? "nobody" : people[static_cast<size_t>(who.n)].name; }
	node known(const std::string & name) const {
		for (size_t i = 0; i < people.size(); i++)
			if (people[i].name == name)
				return { static_cast<int>(i) };
		return {};
	}
	person & of(node who) { return people.at(static_cast<size_t>(who.n)); }

	bool here(node who) { return who.n >= 0 && of(who).alive; }
	node player() {
		for (size_t i = 0; i < people.size(); i++)
			if (people[i].kind == darkling::PLAYER)
				return people[i].alive ? node { static_cast<int>(i) } : node {};
		return {};
	}
	vec place_of(node who) { return who.n < 0 ? vec {} : of(who).at; }
	int32_t kind_of(node who) { return who.n < 0 ? -1 : of(who).kind; }
	int32_t others() const { return static_cast<int32_t>(people.size()); }
	node other(int32_t i) const { return { i }; }

	// A line about someone; false if it isn't one.
	bool tell_of(const words & w) {
		if (w[0] == "someone") {
			int32_t kind = 0;
			while (w.at(2) != darkling::Kind_names[kind])
				kind++;
			const person p { w[1], kind, vec_at(w, 3), true, false, true };
			if (known(p.name).n < 0)
				people.push_back(p);
			else
				of(known(p.name)) = p;
		} else if (w[0] == "alive" || w[0] == "attacking" || w[0] == "open") {
			person & p = of(known(w.at(1)));
			(w[0] == "alive" ? p.alive : w[0] == "attacking" ? p.attacking : p.open) = w.at(2) == "1";
		} else {
			return false;
		}
		return true;
	}
};

// The next line that says something, in words; false at the end.
inline bool next(std::istream & in, words & w) {
	std::string line;
	while (std::getline(in, line)) {
		std::istringstream text(line);
		w.clear();
		for (std::string s; text >> s;)
			w.push_back(s);
		if (!w.empty() && w[0][0] != '#')
			return true;
	}
	return false;
}

// A scenario's lines after its first, on t. sets(t, w) and does(t, w, said) are the program's own lines, each false for
// one that isn't its: what only changes what t senses, and what has the script act. state(t): how it is.
template <class T, class Sets, class Does, class State>
bool play(T & t, std::istream & in, FILE * out, Sets sets, Does does, State state) {
	for (words w; next(in, w);) {
		if (t.tell_of(w) || sets(t, w))
			continue;
		std::string said;
		if (!does(t, w, said)) {
			fprintf(stderr, "can't read: %s\n", w[0].c_str());
			return false;
		}
		fprintf(out, "%s%s:%s | %s\n", w[0].c_str(), said.c_str(), t.did.empty() ? " -" : t.did.c_str(), state(t).c_str());
		t.did.clear();
	}
	return true;
}

// The program: out_dir scenario.scenario..., each scenario's trace to out_dir. play(w, in, out): one whose first line is w.
template <class Play> int main(int argc, char ** argv, Play play) {
	if (argc < 3) {
		fprintf(stderr, "usage: %s out_dir scenario.scenario...\n", argv[0]);
		return 2;
	}
	for (int i = 2; i < argc; i++) {
		std::string name = argv[i];
		name = name.substr(name.find_last_of('/') + 1);
		name = std::string(argv[1]) + "/" + name.substr(0, name.rfind('.')) + ".trace";
		std::ifstream in(argv[i]);
		FILE * out = fopen(name.c_str(), "w");
		words w;
		if (!out || !next(in, w) || !play(w, in, out)) {
			fprintf(stderr, "%s: failed at %s\n", argv[0], argv[i]);
			return 2;
		}
		fclose(out);
	}
	return 0;
}

} // namespace trace
