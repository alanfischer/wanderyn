// The C++ host of sample.gd (sample_host.gd's twin), and a run of it: prints what it said, a
// line each, as run_sample.gd does in Godot. ../run.sh builds it on gdsub.py's sample_gen.h.
#include <stdint.h>
#include <stdio.h>

struct host {
	using real = double;
	static constexpr real lit(double x) { return x; }

	void out(int32_t x) { printf("%d\n", x); }
	void out_real(real x) { printf("%.4f\n", x); }
	void out_bool(bool b) { printf("%s\n", b ? "true" : "false"); }
};

#include "sample_gen.h"

int main() {
	sample::Sample<host> s;
	s.run();
	return 0;
}
