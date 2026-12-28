// Plays brain scenarios (native/tests/brains/*.scenario) through the C++ that gdsub.py makes of
// the game objects' brains (scripts/darkling/darkling_brain.gd, scripts/golem/golem_brain.gd,
// scripts/brains/*_brain.gd), on a
// body that answers what each scenario says it senses and writes down what the brain has it do,
// and writes each scenario's trace: the one native/tests/brains/*.trace holds, and that the
// GDScript brains (brain_trace.gd) write too. ./run.sh compares them.
//
//   brain_trace out_dir scenario.scenario...
//
// A scenario names its brain first ("brain darkling", "brain golem", "brain pickup", "brain
// weapon", "brain health", "brain crossbow"). The brains' floats are thousandths here, as on the calculator.
#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include <map>
#include <string>
#include <vector>

#include "crossbow_gen.h"
#include "darkling_gen.h"
#include "golem_gen.h"
#include "health_gen.h"
#include "pickup_gen.h"
#include "weapon_gen.h"

namespace {

int32_t thousandths(const char * s) { return static_cast<int32_t>(lround(atof(s) * 1000.0)); }
std::string text_of(int32_t v) {
	char buf[32];
	snprintf(buf, sizeof buf, "%.3f", v / 1000.0);
	return buf;
}

// A Vector3, in thousandths.
struct vec {
	int32_t x = 0, y = 0, z = 0;
	vec operator+(const vec & b) const { return { x + b.x, y + b.y, z + b.z }; }
	vec operator-(const vec & b) const { return { x - b.x, y - b.y, z - b.z }; }
	vec operator-() const { return { -x, -y, -z }; }
	vec operator*(int32_t k) const {
		return { static_cast<int32_t>(int64_t(x) * k / 1000), static_cast<int32_t>(int64_t(y) * k / 1000),
			     static_cast<int32_t>(int64_t(z) * k / 1000) };
	}
	int32_t length() const { return static_cast<int32_t>(sqrt(double(x) * x + double(y) * y + double(z) * z)); }
	int32_t distance_to(const vec & b) const { return (*this - b).length(); }
};
std::string text_of(const vec & v) { return text_of(v.x) + " " + text_of(v.y) + " " + text_of(v.z); }

// Every brain's body at once: what it senses, as the scenario sets it (thousandths: a flag set
// to 1 is 1000), and what it did, written down.
struct body {
	using real = int32_t;
	std::map<std::string, real> sense { { "ground", 1000 }, { "alive", 1000 }, { "takes", 1000 } };
	std::string did;
	const char * const * anim_names = darkling::Anim_names; // the brain's whose animate() this is

	real get(const char * k) { return sense[k]; }
	bool on(const char * k) { return sense[k] != 0; }
	void note(const std::string & what) { did += " " + what + ";"; }

	// The darkling's.
	bool has_target() { return on("target"); }
	real distance_to_target() { return get("distance"); }
	real target_distance_from_spawn() { return get("from_spawn"); }
	bool sees_target() { return on("sees"); }
	bool on_ground() { return on("ground"); }
	bool rolled_into_something() {
		note("rolled_into_something");
		return on("rolled");
	}
	real height_above_spawn() { return get("height"); }
	bool animation_over() { return on("over"); }
	real animation_time() { return get("time"); }
	void drop_dead_target() {}
	void target_player() { note("target_player"); }
	void choose_target() { note("choose_target"); }
	void hide_away() { note("hide_away"); }
	void fall_from_sky() { note("fall_from_sky"); }
	void roll_toward_target() { note("roll_toward_target"); }
	void land() { note("land"); }
	void stand_up() { note("stand_up"); }
	void stop() { note("stop"); }
	void face_target(real dt) { note("face_target " + text_of(dt)); }
	void walk_toward_target() { note("walk_toward_target"); }
	void animate(int32_t a) { note(std::string("animate ") + anim_names[a]); }
	void strike() { note("strike"); }
	void leap() { note("leap"); }
	void hurt_target(real reach) { note("hurt_target " + text_of(reach)); }
	// The golem's (and the darkling's above).
	void play_once(int32_t a) { note(std::string("play_once ") + anim_names[a]); }
	void roar() { note("roar"); }
	void throw_rock() { note("throw_rock"); }
	// The pickup's.
	bool toucher_alive() { return on("alive"); }
	bool give() {
		note("give");
		return on("takes");
	}
	real respawn_time() { return get("respawn"); }
	void disappear() { note("disappear"); }
	void reappear() { note("reappear"); }
	// The weapon's (and strike, above).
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
	// The health's.
	void hit() { note("hit"); }
	void die() { note("die"); }
};

// One scenario's trace, or false if it can't be read.
bool play(const char * path, FILE * out) {
	FILE * f = fopen(path, "r");
	if (!f) {
		perror(path);
		return false;
	}
	body b;
	darkling::brain<body> mind;
	golem::brain<body> boss;
	pickup::brain<body> grab;
	weapon::brain<body> blow;
	health::brain<body> life;
	crossbow::brain<body, vec> shot;
	mind.body = boss.body = grab.body = blow.body = life.body = shot.body = &b;
	std::string kind;
	char line[256];
	bool ok = true;
	while (ok && fgets(line, sizeof line, f)) {
		char w[7][64] = {};
		const int n = sscanf(line, "%63s %63s %63s %63s %63s %63s %63s", w[0], w[1], w[2], w[3], w[4], w[5], w[6]);
		auto vec_at = [&](int i) { return vec { thousandths(w[i]), thousandths(w[i + 1]), thousandths(w[i + 2]) }; };
		if (n <= 0 || w[0][0] == '#')
			continue;
		const std::string c = w[0];
		if (c == "brain") {
			kind = w[1];
			b.anim_names = kind == "golem" ? golem::Anim_names : darkling::Anim_names;
		} else if (c == "sense" && n == 3) {
			const int32_t v = thousandths(w[2]);
			if (strcmp(w[1], "health") == 0)
				life.health = v;
			else
				b.sense[w[1]] = v;
		} else if (c == "nobody") {
			b.targets_.clear();
		} else if (c == "target" && n == 6) { // where, whether it's there, whether it's the one struck
			b.targets_.push_back({ vec_at(1), w[4][0] == '1', w[5][0] == '1' });
		} else if (kind == "darkling") {
			if (c == "start") {
				mind.start(strcmp(w[1], "sky") == 0);
			} else if (c == "think") {
				b.did.clear();
				mind.think(thousandths(w[1]));
				fprintf(out, "%s:%s\n", darkling::State_names[mind.state], b.did.empty() ? " -" : b.did.c_str());
			} else if (c == "attacking") {
				fprintf(out, "attacking %d\n", mind.attacking() ? 1 : 0);
			} else {
				ok = false;
			}
		} else if (kind == "golem") {
			if (c == "think") {
				b.did.clear();
				boss.think(thousandths(w[1]));
				fprintf(out, "%s:%s\n", golem::State_names[boss.state], b.did.empty() ? " -" : b.did.c_str());
			} else if (c == "attacking") {
				fprintf(out, "attacking %d\n", boss.attacking() ? 1 : 0);
			} else if (c == "can_be_hurt") {
				fprintf(out, "can_be_hurt %d\n", boss.can_be_hurt() ? 1 : 0);
			} else if (c == "fall") {
				boss.fall();
				fprintf(out, "fall: %s\n", golem::State_names[boss.state]);
			} else {
				ok = false;
			}
		} else {
			b.did.clear();
			std::string said;
			if (c == "think" && kind == "pickup")
				grab.think(thousandths(w[1]));
			else if (c == "think" && kind == "health")
				life.think(thousandths(w[1]));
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
			else if (c == "hurt")
				said = life.hurt(thousandths(w[1])) ? " -> 1" : " -> 0";
			else if (c != "think")
				ok = false;
			std::string state;
			if (kind == "pickup")
				state = std::string("available ") + (grab.available ? "1" : "0") + " retake " + text_of(grab.retake_wait) +
				        " respawn " + text_of(grab.respawn_wait);
			else if (kind == "weapon")
				state = std::string("busy ") + (blow.busy ? "1" : "0");
			else if (kind == "crossbow")
				state = std::string("flying ") + (shot.flying ? "1" : "0") + " age " + text_of(shot.age);
			else
				state = "health " + text_of(life.health) + " dead " + (life.dead ? "1" : "0") + " cooldown " + text_of(life.cooldown);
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
