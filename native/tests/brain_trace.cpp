// Plays brain scenarios (native/tests/brains/*.scenario) through the C++ that gdsub.py makes of the items' and
// weapons' brains (scripts/brains/*_brain.gd), on a body that answers what each scenario says it senses and
// writes down what the brain has it do, and writes each scenario's trace: the one native/tests/brains/*.trace
// holds, and that the GDScript brains (brain_trace.gd) write too. ./run.sh compares them.
//
//   brain_trace out_dir scenario.scenario...
//
// A scenario names its brain first ("brain pickup", "brain weapon", "brain crossbow"). The brains' floats are
// thousandths here, as on the calculator.
#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include <map>
#include <string>
#include <vector>

#include "crossbow_gen.h"
#include "pickup_gen.h"
#include "vec.h"
#include "weapon_gen.h"

namespace {

int32_t thousandths(const char * s) { return static_cast<int32_t>(lround(atof(s) * 1000.0)); }
std::string text_of(int32_t v) {
	char buf[32];
	snprintf(buf, sizeof buf, "%.3f", v / 1000.0);
	return buf;
}

// The devices' own Vector3 (extern/lite-godot/src/vec.h), written down in thousandths.
using space::vec;
std::string text_of(const vec & v) { return text_of(v.get_x()) + " " + text_of(v.get_y()) + " " + text_of(v.get_z()); }

// Every brain's body at once: what it senses, as the scenario sets it (thousandths: a flag set
// to 1 is 1000), and what it did, written down.
struct body {
	using real = int32_t;
	std::map<std::string, real> sense { { "alive", 1000 }, { "takes", 1000 } };
	std::string did;

	real get(const char * k) { return sense[k]; }
	bool on(const char * k) { return sense[k] != 0; }
	void note(const std::string & what) { did += " " + what + ";"; }

	// The pickup's.
	bool toucher_alive() { return on("alive"); }
	bool give() {
		note("give");
		return on("takes");
	}
	real respawn_time() { return get("respawn"); }
	void disappear() { note("disappear"); }
	void reappear() { note("reappear"); }
	// The weapon's.
	void strike() { note("strike"); }
	void swing() { note("swing"); }
	// The crossbow's: who there is (struck: 1 for the one it met).
	struct target {
		vec at;
		bool here, struck;
	};
	std::vector<target> targets_;
	void launch(const vec & from, const vec & velocity) { note("launch " + text_of(from) + " at " + text_of(velocity)); }
	int32_t targets() { return static_cast<int32_t>(targets_.size()); }
	bool target_here(int32_t i) { return targets_[i].here; }
	vec target_at(int32_t i) { return targets_[i].at; }
	bool struck(int32_t i) { return targets_[i].struck; }
	void hurt(int32_t i, real damage) { note("hurt " + std::to_string(i) + " " + text_of(damage)); }
	void vanish() { note("vanish"); }
	void explode(const vec & at) { note("explode " + text_of(at)); }
};

// One scenario's trace, or false if it can't be read.
bool play(const char * path, FILE * out) {
	FILE * f = fopen(path, "r");
	if (!f) {
		perror(path);
		return false;
	}
	body b;
	pickup::brain<body> grab;
	weapon::brain<body> blow;
	crossbow::brain<body, vec> shot;
	grab.body = blow.body = shot.body = &b;
	std::string kind;
	char line[256];
	bool ok = true;
	while (ok && fgets(line, sizeof line, f)) {
		char w[7][64] = {};
		const int n = sscanf(line, "%63s %63s %63s %63s %63s %63s %63s", w[0], w[1], w[2], w[3], w[4], w[5], w[6]);
		auto vec_at = [&](int i) { return vec::make(thousandths(w[i]), thousandths(w[i + 1]), thousandths(w[i + 2])); };
		if (n <= 0 || w[0][0] == '#')
			continue;
		const std::string c = w[0];
		if (c == "brain") {
			kind = w[1];
		} else if (c == "sense" && n == 3) {
			b.sense[w[1]] = thousandths(w[2]);
		} else if (c == "nobody") {
			b.targets_.clear();
		} else if (c == "target" && n == 6) { // where, whether it's there, whether it's the one struck
			b.targets_.push_back({ vec_at(1), w[4][0] == '1', w[5][0] == '1' });
		} else {
			b.did.clear();
			std::string said;
			if (c == "think" && kind == "pickup")
				grab.think(thousandths(w[1]));
			else if (c == "think" && kind == "crossbow")
				shot.think(thousandths(w[1]));
			else if (c == "fire" && n == 7)
				shot.fire(vec_at(1), vec_at(4));
			else if (c == "met" && n == 4)
				shot.met(vec_at(1));
			else if (c == "touched")
				said = grab.touched() ? " -> 1" : " -> 0";
			else if (c == "taken")
				grab.taken();
			else if (c == "dropped")
				grab.dropped();
			else if (c == "use")
				blow.use();
			else if (c == "finished")
				blow.finished();
			else if (c != "think")
				ok = false;
			std::string state;
			if (kind == "pickup")
				state = std::string("available ") + (grab.available ? "1" : "0") + " retake " + text_of(grab.retake_wait) +
				        " respawn " + text_of(grab.respawn_wait);
			else if (kind == "weapon")
				state = std::string("busy ") + (blow.busy ? "1" : "0");
			else
				state = std::string("flying ") + (shot.flying ? "1" : "0") + " age " + text_of(shot.age);
			if (ok)
				fprintf(out, "%s%s:%s | %s\n", c.c_str(), said.c_str(), b.did.empty() ? " -" : b.did.c_str(), state.c_str());
		}
		if (!ok)
			fprintf(stderr, "brain_trace: %s: can't read: %s", path, line);
	}
	fclose(f);
	return ok;
}

} // namespace

int main(int argc, char ** argv) {
	if (argc < 3) {
		fprintf(stderr, "usage: brain_trace out_dir scenario.scenario...\n");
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
