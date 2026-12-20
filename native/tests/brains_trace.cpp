// Plays a scenario of one of the small shared brains (native/tests/brains/*.scenario: a pickup's,
// a weapon's or a creature's health, scripts/brains/) through its C++, on a body that answers as
// the scenario says and writes down what the brain has it do, and prints after each step what was
// done and the brain's state: the trace that native/tests/brains/*.trace holds, and that the
// GDScript brains (brains_trace.gd) print too. ./run.sh compares them.
//
//   brains_trace scenario.scenario
//
// The brains' floats are thousandths here, as on the calculator.
#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include <string>

#include "creature.h"
#include "item.h"

namespace {

int32_t thousandths(const char * s) { return static_cast<int32_t>(lround(atof(s) * 1000.0)); }
std::string real(int32_t v) {
	char buf[32];
	snprintf(buf, sizeof buf, "%.3f", v / 1000.0);
	return buf;
}

// Every brain's body at once: what it answers, as the scenario sets it; what it did, written down.
struct body {
	bool alive = true, takes = true;
	int32_t respawn = 0;
	std::string did;
	void note(const char * what) { did += std::string(" ") + what + ";"; }

	bool toucher_alive() const { return alive; }
	bool give() {
		note("give");
		return takes;
	}
	int32_t respawn_time() const { return respawn; }
	void disappear() { note("disappear"); }
	void reappear() { note("reappear"); }
	void swing() { note("swing"); }
	void strike() { note("strike"); }
	void hit() { note("hit"); }
	void die() { note("die"); }
};

} // namespace

int main(int argc, char ** argv) {
	if (argc != 2) {
		fprintf(stderr, "usage: brains_trace scenario.scenario\n");
		return 2;
	}
	FILE * f = fopen(argv[1], "r");
	if (!f) {
		perror(argv[1]);
		return 2;
	}
	body b;
	pickup::brain<body> grab;
	weapon::brain<body> blow;
	health::brain<body> life;
	grab.body = blow.body = life.body = &b;
	std::string kind;
	char line[256];
	while (fgets(line, sizeof line, f)) {
		char w[3][64] = {};
		const int n = sscanf(line, "%63s %63s %63s", w[0], w[1], w[2]);
		if (n <= 0 || w[0][0] == '#')
			continue;
		const std::string c = w[0];
		if (c == "brain") {
			kind = w[1];
			continue;
		}
		if (c == "sense") {
			const std::string k = w[1];
			if (k == "alive")
				b.alive = strcmp(w[2], "1") == 0;
			else if (k == "takes")
				b.takes = strcmp(w[2], "1") == 0;
			else if (k == "respawn")
				b.respawn = thousandths(w[2]);
			else if (k == "health")
				life.health = thousandths(w[2]);
			else {
				fprintf(stderr, "brains_trace: no sense %s\n", w[1]);
				return 2;
			}
			continue;
		}
		b.did.clear();
		std::string said;
		if (c == "think") {
			const int32_t dt = thousandths(w[1]);
			if (kind == "pickup")
				grab.think(dt);
			else if (kind == "health")
				life.think(dt);
		} else if (c == "touched") {
			said = grab.touched() ? " -> 1" : " -> 0";
		} else if (c == "taken") {
			grab.taken();
		} else if (c == "dropped") {
			grab.dropped();
		} else if (c == "use") {
			blow.use();
		} else if (c == "finished") {
			blow.finished();
		} else if (c == "hurt") {
			said = life.hurt(thousandths(w[1])) ? " -> 1" : " -> 0";
		} else {
			fprintf(stderr, "brains_trace: can't read: %s", line);
			return 2;
		}
		std::string state;
		if (kind == "pickup")
			state = std::string("available ") + (grab.available ? "1" : "0") + " retake " + real(grab.retake_wait) +
			        " respawn " + real(grab.respawn_wait);
		else if (kind == "weapon")
			state = std::string("busy ") + (blow.busy ? "1" : "0");
		else
			state = "health " + real(life.health) + " dead " + (life.dead ? "1" : "0") + " cooldown " + real(life.cooldown);
		printf("%s%s:%s | %s\n", c.c_str(), said.c_str(), b.did.empty() ? " -" : b.did.c_str(), state.c_str());
	}
	fclose(f);
	return 0;
}
