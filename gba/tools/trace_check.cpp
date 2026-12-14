// Spike 0b on the PC: builds the trace set the GBA times, and checks the hull blob's fixed16
// trace against the game's, in double.
//
//   trace_check MAP.bsp HULLS.bin TRACES.bin
//
// One trace, hop-godot's hopbsp, three ways:
//
// 1. The reference: the BSP as it is, in double, exactly as the game loads it.
// 2. The blob's trees with the BSP's own planes, in double. The blob rewrites hull 0 as a
//    clipnode tree (tools/convert_hulls.py), so this must match the reference exactly: it
//    checks the conversion.
// 3. The blob, in fixed16: what the GBA runs. Measured against the reference, which is the
//    precision fixed16 costs.
//
// It also writes TRACES.bin: game-like traces, their inputs on the Q16.16 grid so double and
// fixed16 see the same segment. Standing spots come from dropping random empty points to the
// floor with the reference trace.
#include <hop_bsp_traceable.h>

#include <algorithm>
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <vector>

#include "hull_blob.h"

namespace {

using F = hop::fixed16;

std::vector<uint8_t> read_file(const char * path) {
	FILE * f = fopen(path, "rb");
	if (!f) {
		fprintf(stderr, "can't read %s\n", path);
		exit(1);
	}
	std::vector<uint8_t> v;
	uint8_t buf[65536];
	size_t n;
	while ((n = fread(buf, 1, sizeof buf, f)) > 0)
		v.insert(v.end(), buf, buf + n);
	fclose(f);
	return v;
}

uint32_t rng = 12345;
uint32_t next() {
	rng ^= rng << 13;
	rng ^= rng >> 17;
	rng ^= rng << 5;
	return rng;
}
double uniform(double lo, double hi) { return lo + (hi - lo) * (next() / 4294967296.0); }
int32_t q(double x) { return static_cast<int32_t>(std::lround(x * 65536.0)); }
double d(int32_t r) { return r / 65536.0; }

struct reference {
	hopbsp::map_data map;
	hopbsp::hull<double> h[4];
	double mins[3], maxs[3];
};

bool open_at(const reference & ref, int hull, const double p[3]) {
	return (hopbsp::BLOCK_SOLID & hopbsp::blocking_bit(hopbsp::hull_point_contents(ref.h[hull], ref.h[hull].root, p))) ==
	       0;
}

// A random point in open space for `hull`, on the Q16.16 grid.
void open_point(const reference & ref, int hull, double p[3]) {
	for (;;) {
		for (int i = 0; i < 3; ++i)
			p[i] = d(q(uniform(ref.mins[i], ref.maxs[i])));
		if (open_at(ref, hull, p))
			return;
	}
}

// Where something of `hull` (or a box of `half` on hull 0) comes to stand below a random open
// point, on the grid. False if what it lands on isn't a floor.
bool standing_point(const reference & ref, int hull, const double * half, double p[3]) {
	double a[3], b[3];
	open_point(ref, hull, a);
	b[0] = a[0], b[1] = a[1], b[2] = a[2] - 4096;
	hopbsp::hull_trace<double> t = half ? hopbsp::hull_sweep_box(ref.h[hull], a, b, hopbsp::BLOCK_SOLID, half, 0.0)
	                            : hopbsp::hull_sweep(ref.h[hull], a, b);
	if (!t.hit || t.normal[2] < 0.7)
		return false;
	for (int i = 0; i < 3; ++i)
		p[i] = d(q(t.endpos[i]));
	return open_at(ref, hull, p);
}

hulls::trace_input make(int hull, const double a[3], const double b[3], const double * half = nullptr) {
	hulls::trace_input t {};
	t.hull = hull;
	t.blocking = hopbsp::BLOCK_SOLID;
	for (int i = 0; i < 3; ++i) {
		t.start[i] = q(a[i]);
		t.end[i] = q(b[i]);
		t.half[i] = half ? q(half[i]) : 0;
	}
	return t;
}

// The game's traces, in rough proportion: mostly a walking hull's short moves and probes.
std::vector<hulls::trace_input> make_set(const reference & ref, int count) {
	std::vector<hulls::trace_input> set;
	while (static_cast<int>(set.size()) < count) {
		const uint32_t kind = next() % 100;
		double a[3], b[3];
		if (kind < 55) { // hull 1 or 3 from where it stands: walk, step up, ground probe
			const int hull = kind < 50 ? 1 : 3;
			if (!standing_point(ref, hull, nullptr, a))
				continue;
			const uint32_t move = next() % 10;
			const double yaw = uniform(0, 6.2831853);
			if (move < 6) { // one tick of walking: up to 320 u/s for 50 ms, and a little more
				const double len = uniform(0, 24);
				b[0] = a[0] + len * std::cos(yaw), b[1] = a[1] + len * std::sin(yaw), b[2] = a[2] + uniform(-2, 2);
			} else if (move < 8) { // pmove's ground check, and its step down
				b[0] = a[0], b[1] = a[1], b[2] = a[2] - (move == 6 ? 2 : 18);
			} else { // the step up
				b[0] = a[0], b[1] = a[1], b[2] = a[2] + 18;
			}
			for (int i = 0; i < 3; ++i)
				b[i] = d(q(b[i]));
			set.push_back(make(hull, a, b));
		} else if (kind < 65) { // hull 1 falling for a tick
			open_point(ref, 1, a);
			b[0] = a[0] + uniform(-8, 8), b[1] = a[1] + uniform(-8, 8), b[2] = a[2] - uniform(0, 40);
			for (int i = 0; i < 3; ++i)
				b[i] = d(q(b[i]));
			set.push_back(make(1, a, b));
		} else if (kind < 85) { // a projectile: a point on hull 0, a tick or a hitscan long
			open_point(ref, 0, a);
			const double len = (next() & 1) ? uniform(32, 128) : uniform(128, 2048);
			const double yaw = uniform(0, 6.2831853), pitch = uniform(-1.2, 1.2);
			b[0] = a[0] + len * std::cos(pitch) * std::cos(yaw);
			b[1] = a[1] + len * std::cos(pitch) * std::sin(yaw);
			b[2] = a[2] + len * std::sin(pitch);
			for (int i = 0; i < 3; ++i)
				b[i] = d(q(b[i]));
			set.push_back(make(0, a, b));
		} else { // a small box on hull 0 (an item, a gib, a creature smaller than 32)
			double half[3];
			half[0] = half[1] = d(q(uniform(2, 12)));
			half[2] = d(q(uniform(2, 12)));
			if (!standing_point(ref, 0, half, a))
				continue;
			const double len = uniform(0, 40), yaw = uniform(0, 6.2831853);
			b[0] = a[0] + len * std::cos(yaw), b[1] = a[1] + len * std::sin(yaw), b[2] = a[2] + uniform(-8, 8);
			for (int i = 0; i < 3; ++i)
				b[i] = d(q(b[i]));
			set.push_back(make(0, a, b, half));
		}
	}
	return set;
}

hopbsp::hull_trace<double> run_ref(const reference & ref, const hulls::trace_input & t) {
	double a[3], b[3], half[3];
	bool boxed = false;
	for (int i = 0; i < 3; ++i) {
		a[i] = d(t.start[i]), b[i] = d(t.end[i]), half[i] = d(t.half[i]);
		boxed |= t.half[i] != 0;
	}
	return boxed ? hopbsp::hull_sweep_box(ref.h[t.hull], a, b, t.blocking, half, 0.0)
	             : hopbsp::hull_sweep(ref.h[t.hull], a, b, t.blocking);
}

hopbsp::hull_trace<double> run_tree(const hopbsp::hull<double> hs[4], const hulls::trace_input & t) {
	double a[3], b[3], half[3];
	bool boxed = false;
	for (int i = 0; i < 3; ++i) {
		a[i] = d(t.start[i]), b[i] = d(t.end[i]), half[i] = d(t.half[i]);
		boxed |= t.half[i] != 0;
	}
	return boxed ? hopbsp::hull_sweep_box(hs[t.hull], a, b, t.blocking, half, 0.0)
	             : hopbsp::hull_sweep(hs[t.hull], a, b, t.blocking);
}

const char * kind_of(const hulls::trace_input & t) {
	if (t.hull != 0)
		return t.hull == 1 ? "hull 1" : "hull 3";
	return t.half[0] ? "hull 0 box" : "hull 0 point";
}

} // namespace

int main(int argc, char ** argv) {
	if (argc != 4) {
		fprintf(stderr, "usage: trace_check MAP.bsp HULLS.bin TRACES.bin\n");
		return 2;
	}
	// The reference: hop-godot's hulls over the BSP as it is.
	reference ref;
	const std::vector<uint8_t> bsp = read_file(argv[1]);
	if (!ref.map.load(bsp.data(), bsp.size())) {
		fprintf(stderr, "%s: not a BSP hop-godot reads\n", argv[1]);
		return 1;
	}
	const hop_bsp::BlobView & v = ref.map.view;
	for (int i = 0; i < 4; ++i) {
		ref.h[i].planes = v.planes;
		ref.h[i].leafs = v.leafs;
		ref.h[i].leaf_count = v.leaf_count;
		ref.h[i].root = v.models[0].headnode[i];
		if (i == 0)
			ref.h[i].nodes = v.nodes, ref.h[i].node_count = v.node_count;
		else
			ref.h[i].clipnodes = v.clipnodes, ref.h[i].node_count = v.clipnode_count;
	}
	for (int i = 0; i < 3; ++i)
		ref.mins[i] = v.models[0].mins[i], ref.maxs[i] = v.models[0].maxs[i];

	// The blob: in fixed16, and its trees in double over the BSP's own planes.
	const std::vector<uint8_t> blob = read_file(argv[2]);
	hopbsp::hull<hop::fixed16> hf[4];
	if (!hulls::load_hulls(blob.data(), hf)) {
		fprintf(stderr, "%s: not a hull blob\n", argv[2]);
		return 1;
	}
	hopbsp::hull<double> hd[4];
	for (int i = 0; i < 4; ++i) {
		hd[i].planes = v.planes;
		hd[i].clipnodes = reinterpret_cast<const hop_bsp::BSPClipNode *>(hf[i].clipnodes);
		hd[i].node_count = hf[i].node_count;
		hd[i].root = hf[i].root;
	}

	const int count = 4000;
	const std::vector<hulls::trace_input> set = make_set(ref, count);
	{
		FILE * f = fopen(argv[3], "wb");
		const int32_t n = count;
		fwrite("TRC1", 1, 4, f);
		fwrite(&n, 4, 1, f);
		fwrite(set.data(), sizeof(hulls::trace_input), set.size(), f);
		fclose(f);
	}

	// 1. The blob's trees in double against the BSP's: every field, exactly.
	int unfaithful = 0;
	for (const auto & t : set) {
		const hopbsp::hull_trace<double> r = run_ref(ref, t);
		const hopbsp::hull_trace<double> p = run_tree(hd, t);
		bool same = r.fraction == p.fraction && r.allsolid == p.allsolid && r.hit == p.hit && r.exited == p.exited &&
		            r.exit_fraction == p.exit_fraction;
		for (int i = 0; i < 3; ++i)
			same = same && r.endpos[i] == p.endpos[i] && r.normal[i] == p.normal[i] && r.exit_normal[i] == p.exit_normal[i];
		if (!same && unfaithful++ < 5)
			fprintf(stderr, "the blob's trees differ from the BSP's on trace %d\n", static_cast<int>(&t - set.data()));
	}
	printf("blob trees in double vs the BSP: %d of %d traces differ\n", unfaithful, count);

	// 2. The blob in fixed16 against the BSP in double.
	struct stats {
		int n = 0, hits = 0, flag_mismatch = 0, plane_mismatch = 0;
		std::vector<double> err; // endpoint distance, where both agree on the outcome
	};
	const char * kinds[] = { "hull 1", "hull 3", "hull 0 point", "hull 0 box" };
	stats st[4], all;
	uint64_t hash = 0xcbf29ce484222325ull;
	int worst_i = -1;
	double worst = -1;
	for (int k = 0; k < count; ++k) {
		const auto & t = set[k];
		const hopbsp::hull_trace<double> r = run_ref(ref, t);
		const hopbsp::hull_trace<hop::fixed16> f = hulls::run(hf, t);
		hash = hulls::hash_result(hash, f);
		int ki = 0;
		while (strcmp(kinds[ki], kind_of(t)) != 0)
			++ki;
		for (stats * s : { &st[ki], &all }) {
			++s->n;
			s->hits += r.hit;
			if (r.hit != f.hit || r.allsolid != f.allsolid) {
				++s->flag_mismatch;
				continue;
			}
			if (r.hit) {
				double dot = 0;
				for (int i = 0; i < 3; ++i)
					dot += r.normal[i] * f.normal[i].raw / 65536.0;
				if (dot < 0.999)
					++s->plane_mismatch;
			}
			double e2 = 0;
			for (int i = 0; i < 3; ++i) {
				const double e = r.endpos[i] - f.endpos[i].raw / 65536.0;
				e2 += e * e;
			}
			s->err.push_back(std::sqrt(e2));
			if (s == &all && std::sqrt(e2) > worst)
				worst = std::sqrt(e2), worst_i = k;
		}
	}
	printf("blob in fixed16 vs the BSP in double (endpoint error in map units, where the outcome agrees):\n");
	printf("  %-13s %6s %6s %9s %8s %9s %9s %9s\n", "kind", "traces", "hits", "outcome≠", "plane≠", "mean", "p99", "worst");
	auto row = [](const char * name, stats & s) {
		std::sort(s.err.begin(), s.err.end());
		double sum = 0;
		for (double e : s.err)
			sum += e;
		const size_t n = s.err.size();
		printf("  %-13s %6d %6d %9d %8d %9.5f %9.5f %9.5f\n", name, s.n, s.hits, s.flag_mismatch, s.plane_mismatch,
		       n ? sum / n : 0.0, n ? s.err[n * 99 / 100] : 0.0, n ? s.err.back() : 0.0);
	};
	for (int i = 0; i < 4; ++i)
		row(kinds[i], st[i]);
	row("all", all);
	if (worst_i >= 0) {
		const hopbsp::hull_trace<double> r = run_ref(ref, set[worst_i]);
		const hopbsp::hull_trace<hop::fixed16> f = hulls::run(hf, set[worst_i]);
		printf("  worst endpoint: trace %d (%s), fraction %.6f against %.6f\n", worst_i, kind_of(set[worst_i]),
		       f.fraction.raw / 65536.0, r.fraction);
	}
	printf("TRACE_HASH %08lx%08lx\n", static_cast<unsigned long>(hash >> 32), static_cast<unsigned long>(hash & 0xFFFFFFFFu));
	return unfaithful != 0;
}
