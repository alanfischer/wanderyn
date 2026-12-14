// Spike 0b: hop-godot's BSP hull trace (hop-godot/src/hop_bsp_traceable.h, namespace hopbsp),
// templated on the scalar so it runs in hop's fixed16 on the GBA.
//
// This is the core of that file, ported line for line with `double` replaced by S: the point
// contents walk, Quake's recursive hull check with hop-godot's additions (the mover's box
// expanding the planes, the crosspoint back-off, the exit record), and the sweeps built on
// it. Left out: turned movers (the GBA keeps rotation off), the push-out and the nearest-leaf
// fallback, and the hop::traceable class around it all. The plan is to template the file in
// hop-godot itself, so the game and the GBA share one; this copy is what decides whether
// that is worth doing.
//
// S is double or hop::fixed16. In fixed16 a plane's normal is kept in Q2.30, not Q16.16: the
// plane distance n.p is summed at 64 bits either way (smull on the ARM), but a Q16.16 normal
// is off by up to 2^-17 a component, which moves a sloped plane by ~0.01 units 1,500 units
// from the origin: enough to turn a start just outside DIST_EPSILON into one just inside.
//
// The trees are read through hull::nodes, one format for all
// four hulls: hull 0's nodes are stored like clipnodes, with a leaf's contents in place of
// its index (tools/convert_hulls.py), so one walk serves both kinds of tree.
#pragma once
#include <stdint.h>

#include <hop/fixed16.h>

namespace hulls {

inline constexpr int CONTENTS_EMPTY = -1;
inline constexpr int CONTENTS_SOLID = -2;
inline constexpr int CONTENTS_SKY = -6;

template <typename S> struct math;

template <typename S> struct plane {
	typename math<S>::normal_t normal[3];
	S dist;
	int32_t type; // 0..2: the normal is that axis; anything else, a general plane
};

struct node {
	int32_t planenum;
	int16_t children[2]; // >= 0 another node; < 0 a contents value
};

template <typename S> struct hull {
	const plane<S> * planes = nullptr;
	const node * nodes = nullptr;
	int node_count = 0;
	int root = 0;

	bool valid() const { return planes != nullptr && nodes != nullptr; }
	int planenum(int num) const { return nodes[num].planenum; }
	int child(int num, int side) const { return nodes[num].children[side]; }
};

// The scalar's arithmetic the walk needs beyond + and -, and its plane normals: dot is n.p,
// support is |n|.half (how far a box reaches along n), unit is a normal as an S.
template <> struct math<double> {
	using normal_t = double;
	static double num(int n, int d) { return static_cast<double>(n) / d; }
	static double mul(double a, double b) { return a * b; }
	static double div(double a, double b) { return a / b; }
	static double dot(const double n[3], const double p[3]) { return n[0] * p[0] + n[1] * p[1] + n[2] * p[2]; }
	static double support(const double n[3], const double h[3]) {
		return abs(n[0]) * h[0] + abs(n[1]) * h[1] + abs(n[2]) * h[2];
	}
	static double unit(double n) { return n; }
	static double abs(double a) { return a < 0 ? -a : a; }
};

template <> struct math<hop::fixed16> {
	using S = hop::fixed16;
	using normal_t = int32_t; // Q2.30
	static S num(int n, int d) { return S::from_raw(static_cast<int32_t>((static_cast<int64_t>(n) << 16) / d)); }
	static S mul(S a, S b) { return S::from_raw(S::mul_raw(a.raw, b.raw)); }
	static S div(S a, S b) { return S::from_raw(S::div_raw(a.raw, b.raw)); }
	// Summed at full precision and rounded down once, as hop's fused sums are.
	static S dot(const int32_t n[3], const S p[3]) {
		const int64_t s = static_cast<int64_t>(n[0]) * p[0].raw + static_cast<int64_t>(n[1]) * p[1].raw +
		                  static_cast<int64_t>(n[2]) * p[2].raw;
		return S::from_raw(static_cast<int32_t>(s >> 30));
	}
	static S support(const int32_t n[3], const S h[3]) {
		const int64_t s = static_cast<int64_t>(n[0] < 0 ? -n[0] : n[0]) * h[0].raw +
		                  static_cast<int64_t>(n[1] < 0 ? -n[1] : n[1]) * h[1].raw +
		                  static_cast<int64_t>(n[2] < 0 ? -n[2] : n[2]) * h[2].raw;
		return S::from_raw(static_cast<int32_t>(s >> 30));
	}
	static S unit(int32_t n) { return S::from_raw((n + (1 << 13)) >> 14); }
	static S abs(S a) { return a.raw < 0 ? -a : a; }
};

// Which contents values stop a trace, as a bitmask over -contents (SOLID = -2 -> bit 2).
inline constexpr int blocking_bit(int contents) {
	return (contents >= 0 || contents < -30) ? 1 : (1 << (-contents));
}
inline constexpr int BLOCK_SOLID = blocking_bit(CONTENTS_SOLID);
inline constexpr int CONTENTS_BITS = 0xFFFE;

template <typename S> struct hull_trace {
	S fraction = math<S>::num(1, 1);
	S endpos[3] = {};
	S normal[3] = {};
	bool allsolid = true;
	bool hit = false;
	bool exited = false;
	S exit_fraction = math<S>::num(1, 1);
	S exit_normal[3] = {};
};

// Signed distance of `p` from a plane. Solid is the back side (d < 0).
template <typename S> inline S plane_dist(const plane<S> & pl, const S p[3]) {
	return (pl.type < 3) ? p[pl.type] - pl.dist : math<S>::dot(pl.normal, p) - pl.dist;
}

template <typename S> inline int hull_point_contents_biased(const hull<S> & h, int num, const S p[3], S bias) {
	while (num >= 0) {
		if (num >= h.node_count)
			return CONTENTS_SOLID;
		const S d = plane_dist(h.planes[h.planenum(num)], p) - bias;
		num = h.child(num, d < S {} ? 1 : 0);
	}
	return num;
}

template <typename S> inline int hull_point_contents(const hull<S> & h, int num, const S p[3]) {
	return hull_point_contents_biased(h, num, p, S {});
}

template <typename S> struct sweep_skin {
	S half[3] = {}; // mover half-extents; expands the hull
	S grow = {};    // >= 0: crosspoint back-off
	S bias = {};    // <= 0: the stuck-band plane translation, or 0
	bool boxed = false;
};

// How far an axis-aligned box reaches past its centre along `pl`'s normal.
template <typename S> inline S plane_offset(const plane<S> & pl, const S half[3]) {
	return pl.type < 3 ? half[pl.type] : math<S>::support(pl.normal, half);
}

// Quake's SV_RecursiveHullCheck, with hop-godot's box expansion, back-off and exit record.
// Returns false once the trace has been stopped.
template <typename S>
inline bool recursive_hull_check(const hull<S> & h, int num, S p1f, S p2f, const S p1[3], const S p2[3], int blocking,
                                 hull_trace<S> & tr, const sweep_skin<S> & skin) {
	using m = math<S>;
	if (num < 0) {
		if ((blocking & blocking_bit(num)) == 0)
			tr.allsolid = false;
		return true;
	}
	if (num >= h.node_count)
		return false;

	const plane<S> & pl = h.planes[h.planenum(num)];
	const S t1 = plane_dist(pl, p1) - skin.bias;
	const S t2 = plane_dist(pl, p2) - skin.bias;
	const S off = skin.boxed ? plane_offset(pl, skin.half) : S {};

	if (t1 >= off && t2 >= off)
		return recursive_hull_check(h, h.child(num, 0), p1f, p2f, p1, p2, blocking, tr, skin);
	if (t1 < -off && t2 < -off)
		return recursive_hull_check(h, h.child(num, 1), p1f, p2f, p1, p2, blocking, tr, skin);

	const S eps = m::num(1, 32) + skin.grow; // DIST_EPSILON
	int side;
	S frac;
	if (t1 > t2) {
		side = 0;
		frac = m::div(t1 - off - eps, t1 - t2);
	} else if (t1 < t2) {
		side = 1;
		frac = m::div(t1 + off + eps, t1 - t2);
	} else {
		side = (t1 >= S {}) ? 0 : 1;
		frac = m::num(1, 1);
	}
	if (frac < S {})
		frac = S {};
	if (frac > m::num(1, 1))
		frac = m::num(1, 1);

	S midf = p1f + m::mul(p2f - p1f, frac);
	S mid[3];
	for (int i = 0; i < 3; ++i)
		mid[i] = p1[i] + m::mul(frac, p2[i] - p1[i]);

	if (!recursive_hull_check(h, h.child(num, side), p1f, midf, p1, mid, blocking, tr, skin))
		return false;

	if ((blocking & blocking_bit(hull_point_contents_biased(h, h.child(num, side ^ 1), mid, skin.bias))) == 0) {
		if (tr.allsolid && !tr.exited) {
			tr.exited = true;
			tr.exit_fraction = midf;
			for (int i = 0; i < 3; ++i)
				tr.exit_normal[i] = side == 0 ? -math<S>::unit(pl.normal[i]) : math<S>::unit(pl.normal[i]);
		}
		return recursive_hull_check(h, h.child(num, side ^ 1), midf, p2f, mid, p2, blocking, tr, skin);
	}

	if (tr.allsolid)
		return false; // never got out of the solid area

	for (int i = 0; i < 3; ++i)
		tr.normal[i] = side == 0 ? math<S>::unit(pl.normal[i]) : -math<S>::unit(pl.normal[i]);
	tr.hit = true;

	// Back up if the crosspoint still landed inside solid.
	while ((blocking & blocking_bit(hull_point_contents_biased(h, h.root, mid, skin.bias))) != 0) {
		frac = frac - m::num(1, 10);
		if (frac < S {}) {
			tr.fraction = midf;
			for (int i = 0; i < 3; ++i)
				tr.endpos[i] = mid[i];
			return false;
		}
		midf = p1f + m::mul(p2f - p1f, frac);
		for (int i = 0; i < 3; ++i)
			mid[i] = p1[i] + m::mul(frac, p2[i] - p1[i]);
	}

	tr.fraction = midf;
	for (int i = 0; i < 3; ++i)
		tr.endpos[i] = mid[i];
	return false;
}

template <typename S>
inline hull_trace<S> hull_sweep_skin(const hull<S> & h, const S start[3], const S end[3], int blocking,
                                     const sweep_skin<S> & skin) {
	hull_trace<S> tr;
	for (int i = 0; i < 3; ++i)
		tr.endpos[i] = end[i];
	if (!h.valid()) {
		tr.allsolid = false;
		return tr;
	}
	recursive_hull_check(h, h.root, S {}, math<S>::num(1, 1), start, end, blocking, tr, skin);
	return tr;
}

// The point sweep: players on hulls 1 and 3, projectiles on hull 0.
template <typename S>
inline hull_trace<S> hull_sweep(const hull<S> & h, const S start[3], const S end[3], int blocking = BLOCK_SOLID,
                                S grow = S {}) {
	sweep_skin<S> skin;
	skin.grow = grow;
	return hull_sweep_skin(h, start, end, blocking, skin);
}

// The sweep for a small box on hull 0, which expands the planes by `half` as it descends.
template <typename S>
inline hull_trace<S> hull_sweep_box(const hull<S> & h, const S start[3], const S end[3], int blocking,
                                    const S half[3], S grow = S {}) {
	sweep_skin<S> skin;
	skin.grow = grow;
	for (int i = 0; i < 3; ++i) {
		skin.half[i] = half[i];
		if (half[i] != S {})
			skin.boxed = true;
	}
	return hull_sweep_skin(h, start, end, blocking, skin);
}

} // namespace hulls
