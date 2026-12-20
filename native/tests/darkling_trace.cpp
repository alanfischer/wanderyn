// Plays a darkling scenario (native/tests/darkling/*.scenario) through the C++ darkling brain, on a
// body that answers what the scenario says it sees and writes down what the brain has it do, and
// prints, think by think, the brain's state and those deeds: the trace that
// native/tests/darkling/*.trace holds, and that the GDScript brain (darkling_trace.gd) prints too.
// ./run.sh compares them.
//
//   darkling_trace scenario.scenario
//
// The brain's floats are thousandths here (millimetres, milliseconds), as on the calculator.
#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include <string>

#include "darkling.h"

namespace {

int32_t thousandths(const char * s) { return static_cast<int32_t>(lround(atof(s) * 1000.0)); }

// What the brain sees, as the scenario sets it; what it does, written down.
struct body {
	using real = int32_t;
	bool target = false, sees = false, ground = true, rolled = false, over = false;
	real distance = 0, from_spawn = 0, height = 0, time = 0;
	std::string did;

	void note(const char * what) { did += std::string(" ") + what + ";"; }
	void note_real(const char * what, real v) {
		char buf[64];
		snprintf(buf, sizeof buf, " %s %.3f;", what, v / 1000.0);
		did += buf;
	}

	bool has_target() const { return target; }
	real distance_to_target() const { return distance; }
	real target_distance_from_spawn() const { return from_spawn; }
	bool sees_target() const { return sees; }
	bool on_ground() const { return ground; }
	bool rolled_into_something() {
		note("rolled_into_something");
		return rolled;
	}
	real height_above_spawn() const { return height; }
	bool animation_over() const { return over; }
	real animation_time() const { return time; }

	void drop_dead_target() {}
	void target_player() { note("target_player"); }
	void choose_target() { note("choose_target"); }
	void hide_away() { note("hide_away"); }
	void fall_from_sky() { note("fall_from_sky"); }
	void roll_toward_target() { note("roll_toward_target"); }
	void land() { note("land"); }
	void stand_up() { note("stand_up"); }
	void stop() { note("stop"); }
	void face_target(real dt) { note_real("face_target", dt); }
	void walk_toward_target() { note("walk_toward_target"); }
	void animate(darkling::Anim a) { did += std::string(" animate ") + darkling::Anim_names[a] + ";"; }
	void strike() { note("strike"); }
	void leap() { note("leap"); }
	void hurt_target(real reach) { note_real("hurt_target", reach); }
};

} // namespace

int main(int argc, char ** argv) {
	if (argc != 2) {
		fprintf(stderr, "usage: darkling_trace scenario.scenario\n");
		return 2;
	}
	FILE * f = fopen(argv[1], "r");
	if (!f) {
		perror(argv[1]);
		return 2;
	}
	body b;
	darkling::brain<body> mind;
	mind.body = &b;
	char line[256];
	while (fgets(line, sizeof line, f)) {
		char w[3][64] = {};
		const int n = sscanf(line, "%63s %63s %63s", w[0], w[1], w[2]);
		if (n <= 0 || w[0][0] == '#')
			continue;
		if (strcmp(w[0], "start") == 0) {
			mind.start(strcmp(w[1], "sky") == 0);
		} else if (strcmp(w[0], "think") == 0) {
			b.did.clear();
			mind.think(thousandths(w[1]));
			printf("%s:%s\n", darkling::State_names[mind.state], b.did.empty() ? " -" : b.did.c_str());
		} else if (strcmp(w[0], "attacking") == 0) {
			printf("attacking %d\n", mind.attacking() ? 1 : 0);
		} else if (strcmp(w[0], "sense") == 0 && n == 3) {
			const char * k = w[1];
			const bool on = strcmp(w[2], "1") == 0;
			if (strcmp(k, "target") == 0)
				b.target = on;
			else if (strcmp(k, "sees") == 0)
				b.sees = on;
			else if (strcmp(k, "ground") == 0)
				b.ground = on;
			else if (strcmp(k, "rolled") == 0)
				b.rolled = on;
			else if (strcmp(k, "over") == 0)
				b.over = on;
			else if (strcmp(k, "distance") == 0)
				b.distance = thousandths(w[2]);
			else if (strcmp(k, "from_spawn") == 0)
				b.from_spawn = thousandths(w[2]);
			else if (strcmp(k, "height") == 0)
				b.height = thousandths(w[2]);
			else if (strcmp(k, "time") == 0)
				b.time = thousandths(w[2]);
			else {
				fprintf(stderr, "darkling_trace: no sense %s\n", k);
				return 2;
			}
		} else {
			fprintf(stderr, "darkling_trace: can't read: %s", line);
			return 2;
		}
	}
	fclose(f);
	return 0;
}
