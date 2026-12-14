// Spike 0b: hop-godot's BSP hull trace (src/hop_bsp_hull.h there) in fixed16 on the ARM7. Runs the trace set
// tools/trace_check wrote against the cathedral's hulls (tools/convert_hulls.py), timing each
// trace with the cycle counter, and ends in a hash of every result.
//
// The same file builds for the GBA and for the PC (`trace_host HULLS TRACES`); fixed16 is
// integer arithmetic, so the two hashes must agree (make trace-bench checks). trace_check is
// what measures the results against hop-godot's own trace in double.
//
//   TRACE_CYCLES hull_1 count 2401 mean ... median ... p90 ... worst ...
//   TRACE_HASH 0123456789abcdef
//
// The plan's exit: the average trace in about 5K cycles or less.
#include <stdint.h>
#include <stdio.h>

#include <algorithm>

#include "hull_blob.h"

#if defined(__arm__)
#include "gba.h"
extern "C" const uint8_t hull_blob[], trace_blob[];
#else
#include <vector>
#endif

namespace {

constexpr int max_traces = 4000;
constexpr int kinds = 4;
const char * const kind_names[kinds] = { "hull_1", "hull_3", "hull_0_point", "hull_0_box" };

[[maybe_unused]] int kind_of(const hulls::trace_input & t) {
	if (t.hull != 0)
		return t.hull == 1 ? 0 : 1;
	return t.half[0] ? 3 : 2;
}

#if defined(__arm__)
uint32_t cycles[max_traces] EWRAM_BSS;
uint32_t sorted[max_traces] EWRAM_BSS;
void say(const char * s) { gba::log(s); }
#else
uint32_t cycles[max_traces];
uint32_t sorted[max_traces];
void say(const char * s) { printf("%s\n", s); }
#endif

void report(const char * name, const uint32_t * c, int n) {
	if (n == 0)
		return;
	std::copy(c, c + n, sorted);
	std::sort(sorted, sorted + n);
	uint64_t total = 0;
	for (int i = 0; i < n; ++i)
		total += sorted[i];
	char line[160];
	snprintf(line,
	         sizeof line,
	         "TRACE_CYCLES %s count %d mean %lu median %lu p90 %lu worst %lu",
	         name,
	         n,
	         static_cast<unsigned long>(total / n),
	         static_cast<unsigned long>(sorted[n / 2]),
	         static_cast<unsigned long>(sorted[n * 9 / 10]),
	         static_cast<unsigned long>(sorted[n - 1]));
	say(line);
}

void run_all(const uint8_t * hull_bytes, const uint8_t * trace_bytes) {
	hopbsp::hull<hop::fixed16> hs[4];
	if (!hulls::load_hulls(hull_bytes, hs)) {
		say("not a hull blob");
		return;
	}
	const int n = std::min(hulls::trace_count(trace_bytes), max_traces);
	const hulls::trace_input * set = hulls::traces(trace_bytes);
	uint64_t hash = 0xcbf29ce484222325ull;
#if defined(__arm__)
	say("PROFILE START traces");
#endif
	for (int i = 0; i < n; ++i) {
#if defined(__arm__)
		const uint32_t t0 = gba::cycles();
		const hopbsp::hull_trace<hop::fixed16> r = hulls::run(hs, set[i]);
		cycles[i] = gba::cycles() - t0;
#else
		const hopbsp::hull_trace<hop::fixed16> r = hulls::run(hs, set[i]);
#endif
		hash = hulls::hash_result(hash, r);
	}
#if defined(__arm__)
	say("PROFILE STOP");
	// Per kind, then all of them.
	static uint32_t by_kind[max_traces] EWRAM_BSS;
	for (int k = 0; k < kinds; ++k) {
		int m = 0;
		for (int i = 0; i < n; ++i)
			if (kind_of(set[i]) == k)
				by_kind[m++] = cycles[i];
		report(kind_names[k], by_kind, m);
	}
	report("all", cycles, n);
#endif
	char line[80];
	snprintf(line,
	         sizeof line,
	         "TRACE_HASH %08lx%08lx",
	         static_cast<unsigned long>(hash >> 32),
	         static_cast<unsigned long>(hash & 0xFFFFFFFFu));
	say(line);
}

} // namespace

#if defined(__arm__)
extern "C" int main() {
	gba::paint_stack();
	gba::set_cart_timing();
	gba::start_log();
	gba::start_cycle_counter();
	run_all(hull_blob, trace_blob);
	char line[80];
	snprintf(line, sizeof line, "MEMORY stack %lu of %lu", static_cast<unsigned long>(gba::stack_used()),
	         static_cast<unsigned long>(gba::stack_size()));
	say(line);
	say("BENCH DONE");
	for (;;) {
	}
}
#else
static std::vector<uint8_t> read_file(const char * path) {
	std::vector<uint8_t> v;
	FILE * f = fopen(path, "rb");
	if (!f)
		return v;
	uint8_t buf[65536];
	size_t got;
	while ((got = fread(buf, 1, sizeof buf, f)) > 0)
		v.insert(v.end(), buf, buf + got);
	fclose(f);
	return v;
}

int main(int argc, char ** argv) {
	if (argc != 3) {
		fprintf(stderr, "usage: trace_host HULLS.bin TRACES.bin\n");
		return 2;
	}
	const std::vector<uint8_t> h = read_file(argv[1]), t = read_file(argv[2]);
	if (h.empty() || t.empty()) {
		fprintf(stderr, "can't read the blobs\n");
		return 1;
	}
	run_all(h.data(), t.data());
	return 0;
}
#endif
