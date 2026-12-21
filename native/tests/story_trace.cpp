// Plays a story scenario (native/tests/story/*.scenario) through the C++ story, and prints what it
// said at each think: the trace that native/tests/story/*.trace holds, and that the GDScript
// story (native/tests/story_trace.gd) prints too. ./run.sh compares them.
//
//   story_trace float|q16 scenario.scenario
//
// float runs it in Godot's space (metres, y up), as the game would; q16 in the calculator's
// (Q16 map units, z up), each position turned the way native/tools/convert.py turns the map's.
#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "story.h"

using namespace story;

namespace {

template <size_t N> int find(const char * const (&names)[N], const char * name, const char * what) {
	for (size_t i = 0; i < N; ++i)
		if (strcmp(names[i], name) == 0)
			return static_cast<int>(i);
	fprintf(stderr, "story_trace: no %s %s\n", what, name);
	exit(2);
}

void put(float (&p)[3], double x, double y, double z) {
	p[0] = static_cast<float>(x);
	p[1] = static_cast<float>(y);
	p[2] = static_cast<float>(z);
}
// Godot's x, y, z in metres to the map's, as convert.py: x is -x, y is z, z is y; 40 units to
// the metre, Q16.
void put(int32_t (&p)[3], double x, double y, double z) {
	const double g[3] = { -x, z, y };
	for (int i = 0; i < 3; ++i)
		p[i] = static_cast<int32_t>(lround(g[i] * 40.0 * 65536.0));
}

void print(const command & c) {
	auto actor_name = [](uint8_t a) { return a == nobody ? "NOBODY" : Actor_names[a]; };
	switch (c.what) {
	case act::face:
		printf(" face %s %s;", actor_name(c.who), actor_name(c.target));
		break;
	case act::say:
		printf(" say %s %d %s;", actor_name(c.who), c.arg, actor_name(c.target));
		break;
	case act::walk:
		printf(" walk %s %s;", actor_name(c.who), Point_names[c.arg]);
		break;
	case act::play:
		printf(" play %s;", Music_names[c.arg]);
		break;
	case act::load_level_2:
		printf(" load_level_2;");
		break;
	case act::show_portal:
		printf(" show_portal;");
		break;
	case act::credits:
		printf(" credits;");
		break;
	}
}

template <typename T> int run(const space<T> & s, FILE * in) {
	machine<T> tale(s);
	facts<T> f;
	char line[256];
	while (fgets(line, sizeof line, in)) {
		char word[32] = "", name[32] = "";
		double x = 0, y = 0, z = 0;
		if (sscanf(line, "%31s", word) != 1 || word[0] == '#')
			continue;
		if (strcmp(word, "think") == 0) {
			command said[8];
			const int n = tale.think(f, said, 8);
			printf("%s:", Step_names[tale.get_step()]);
			for (int i = 0; i < n; ++i)
				print(said[i]);
			printf("%s\n", n ? "" : " -");
		} else if (strcmp(word, "step") == 0 && sscanf(line, "%*s %31s", name) == 1) {
			tale.set_step(static_cast<Step>(find(Step_names, name, "step")));
		} else if (strcmp(word, "here") == 0 && sscanf(line, "%*s %31s %lf %lf %lf", name, &x, &y, &z) == 4) {
			const int a = find(Actor_names, name, "actor");
			f.present[a] = true;
			put(f.pos[a], x, y, z);
		} else if (strcmp(word, "gone") == 0 && sscanf(line, "%*s %31s", name) == 1) {
			f.present[find(Actor_names, name, "actor")] = false;
		} else if (strcmp(word, "speaking") == 0 && sscanf(line, "%*s %31s", name) == 1) {
			f.speaking[find(Actor_names, name, "actor")] = true;
		} else if (strcmp(word, "silent") == 0 && sscanf(line, "%*s %31s", name) == 1) {
			f.speaking[find(Actor_names, name, "actor")] = false;
		} else if (strcmp(word, "point") == 0 && sscanf(line, "%*s %31s %lf %lf %lf", name, &x, &y, &z) == 4) {
			const int p = find(Point_names, name, "point");
			f.has[p] = true;
			put(f.at[p], x, y, z);
		} else if (strcmp(word, "nopoint") == 0 && sscanf(line, "%*s %31s", name) == 1) {
			f.has[find(Point_names, name, "point")] = false;
		} else if (int g[3]; strcmp(word, "golem") == 0 && sscanf(line, "%*s %d %d %d", &g[0], &g[1], &g[2]) == 3) {
			f.golem = g[0];
			f.golem_roaring = g[1];
			f.golem_dead = g[2];
		} else if (int v; strcmp(word, "sword") == 0 && sscanf(line, "%*s %d", &v) == 1) {
			f.sword = v;
		} else if (int v; strcmp(word, "voice") == 0 && sscanf(line, "%*s %d", &v) == 1) {
			f.voice_waiting = v;
		} else {
			fprintf(stderr, "story_trace: can't read: %s", line);
			return 2;
		}
	}
	return 0;
}

} // namespace

int main(int argc, char ** argv) {
	if (argc != 3 || (strcmp(argv[1], "float") != 0 && strcmp(argv[1], "q16") != 0)) {
		fprintf(stderr, "usage: story_trace float|q16 scenario.scenario\n");
		return 2;
	}
	FILE * in = fopen(argv[2], "r");
	if (!in) {
		perror(argv[2]);
		return 2;
	}
	const int r = strcmp(argv[1], "float") == 0 ? run(godot_space, in) : run(map_space, in);
	fclose(in);
	return r;
}
