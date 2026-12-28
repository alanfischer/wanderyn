// See render.h. On the GBA this whole file is ARM code in IWRAM (see gba.ld and the Makefile).
//
// Fixed-point conventions:
//   world positions        Q16 map units (int32), y up, as Godot
//   plane normals          Q30
//   camera basis           Q14 (from the sine table)
//   view-space positions   Q16, x right, y down, z forward
//
// The view is 120 pixels wide (or, with RENDER_WIDE, 240) with a 90 degree horizontal field of
// view (fx = width / 2), and h rows with a vertical focal length fy: 120 for square pixels at
// full height, 60 when each row is shown twice. ky = 240 / fy, and kx = 480 / width.
//
// Texturing. For a pixel (x, y), let r' = (kx x - (240 - kx / 2), ky (y + 1/2 - h/2), 240): the
// view ray through the pixel's centre, scaled by 240 so that it is integer (4x - 238 at 120
// columns). For the face's plane n.p = d
// in view space, with d > 0, a texture coordinate u = s.p + u0 at that pixel is
//
//     u = Pu / Q,   Pu = d (s.r') + u0 (n.r'),   Q = n.r'
//
// and Pu and Q are both linear in x and y, so each is a few adds per pixel step. Spans divide
// (with a reciprocal table) every seg_len pixels and step u and v linearly in between. Faces whose
// depth hardly varies skip all that: see "affine faces" below.
//
// Light. Each face has one light level, a colormap row. With RENDER_LIGHT (the fx-CG50's build)
// and a map converted with --lightmaps, a face with a lightmap is lit by it instead: at each
// segment's ends the light is read from the lightmap (bilinear) at the texel there, and stepped
// across the segment with u and v, each pixel taking its own colormap row.

#include "render.h"

#include <stddef.h>
#include <string.h>

#include "ground.h"
#include "map.h"
#include "tables.h"

#if defined(__arm__)
#define EWRAM_BSS __attribute__((section(".ewram_bss")))
#define IWRAM_DATA __attribute__((section(".iwram_data")))
#define COLD __attribute__((section(".rom_text"), noinline)) // run once a frame or less: ROM
#else
#define EWRAM_BSS
#define IWRAM_DATA
#define COLD
#endif
#define NOINLINE __attribute__((noinline))

#ifndef SEG_SHIFT
#define SEG_SHIFT 4
#endif

namespace renderer {

#ifdef RENDER_WIDE
int width = 120;
#endif

#ifdef RENDER_DEPTH
uint16_t zbuf[max_cells];
static bool depth_on; // this frame: the map has ground or sprites are wanted, so the BSP keeps depth
static bool depth_wanted; // keep_depth()
#else
alignas(4) uint8_t near_w[(max_rows + 3) / 4 * near_stride] EWRAM_BSS;
uint8_t far_w EWRAM_BSS;
static bool near_on; // this frame: the map has ground
#endif

frame_stats stats;
bool profile = false;
COLD static uint32_t no_clock() { return 0; }
uint32_t (*clock)() = no_clock;
void (*leaf_reached)(int l) EWRAM_BSS; // set by whoever marks leaves (watch_leaf)
static uint32_t prof_last;
// Charge the time since the last tick to bucket b.
#define TICK(b) \
	do { \
		if (profile_built && profile) { \
			uint32_t now_ = clock(); \
			stats.cycles[b] += now_ - prof_last; \
			prof_last = now_; \
		} \
	} while (0)

namespace {

#ifdef MAP_LIMITS // max_faces, max_nodes, max_leaves and max_textures, for a build with its maps in it (the GBA's)
#include MAP_LIMITS
#else
// Sized for every Wizard Wars map (the largest, ww_varrock, has 10,174 nodes and 6,616 leaves).
constexpr int max_faces = 16384;
constexpr int max_nodes = 10240;
constexpr int max_leaves = 8192;
constexpr int max_textures = 1024;
#endif
constexpr int vcache_size = 4096; // transformed vertices, by index modulo this: a power of two
constexpr int max_gaps = 12; // undrawn runs a scanline can hold
// Vertices of a face after clipping: each of the six clip planes adds at most one to a convex
// face, so the converter keeps faces to max_poly - 6 (MAX_FACE_VERTS in tools/convert.py).
constexpr int max_poly = 17;
constexpr int32_t near_z = near_plane; // near plane, map units
constexpr int seg_len = 1 << SEG_SHIFT; // pixels between exact texture coordinates

const map::header * hdr;
const map::plane * planes;
const map::node * nodes;
const map::leaf * leaves;
const uint16_t * marks;
const map::face * faces;
#ifdef RENDER_LIGHT
const map::light_map * lightmaps; // one per face, or null: the map has none
const uint8_t * light_bytes;
bool light_on = true; // set_lighting
#endif
const uint16_t * faceverts;
const int32_t * verts;
const map::texture * textures;
const uint8_t * texdata;
const uint8_t * vis;
// Read once a frame or less: in EWRAM, leaving IWRAM to the hot code and data.
const uint16_t * pal EWRAM_BSS;
const map::camera * cams EWRAM_BSS;
int num_cams EWRAM_BSS;
int num_nodes, num_leaves, num_faces, num_verts;

// View.
int vh = max_rows; // rows drawn
int fy = 120, cy = 80, ky = 2; // vertical focal length, centre row, 240 / fy
int cb = 80; // rows below the centre row: vh - cy (not vh / 2 when the horizon is sheared)

uint8_t colormap[map::light_levels * 256] IWRAM_DATA;

// Fog (map::fog), if the map has it: a far plane at its end, where it is all fog, and from its
// start, colormaps seen through more and more fog (in ROM). Without fog, far_z and fog_start_z
// are past everything.
constexpr int max_fog_bins = 64;
const uint8_t * fogmaps;
int32_t far_z = INT32_MAX, fog_start_z = INT32_MAX; // Q16 view z
int32_t fog_g, fog_c, fog_k;
int fog_bins, fog_bin_bits;
uint8_t fog_index; // what is past the far plane, and anything else nothing covers
int fog_levels = 0; // levels of fog, the last all fog
uint8_t fog_bin_level[max_fog_bins + 1];
int32_t recip_tab[257] IWRAM_DATA;
int32_t inv_len[seg_len] IWRAM_DATA; // 65536 / n

// Per frame. A byte a stamp keeps big maps' stamps small; each is cleared when its count comes round.
uint8_t frame;
uint8_t leaf_frame[max_leaves] EWRAM_BSS;
uint8_t node_frame[max_nodes] EWRAM_BSS;
uint8_t vis_frame; // leaf_frame's and node_frame's stamp: a new one when the camera's leaf changes
int vis_leaf EWRAM_BSS; // the leaf they are marked for, -1 none
uint8_t face_frame[max_faces] EWRAM_BSS;
#ifndef RENDER_DEPTH
// The depth past which each face is not drawn, in 16 map units, 255 never: where its longest side
// is under speck_halves half pixels, or its next longest (sides along the axes) under hair_halves.
// Far off, a wooden tower is a hundred such faces, each most of a face's work for a pixel or none.
constexpr int speck_halves = 8, hair_halves = 2, gone_bits = 4;
uint8_t face_gone[max_faces] EWRAM_BSS;
#endif
// Bit n: node n is worth an occlusion test. A test costs a few hundred cycles and nearly always
// fails, so only nodes with enough faces below them to repay it are tested.
#ifndef OCC_MIN_FACES
#define OCC_MIN_FACES 32
#endif
uint8_t occ_worth[max_nodes / 8] EWRAM_BSS;
uint8_t occ_wait EWRAM_BSS; // frames left without occlusion tests (box_occluded)
uint8_t leaf_watch[max_leaves / 8] EWRAM_BSS; // bit l: call leaf_reached when the walk reaches leaf l

// A vertex transformed this frame. A map can have more vertices than the cache has room for
// (ww_chasm has 15,853), so each slot holds whichever vertex last used it.
struct view_vert {
	int32_t x, y, z; // view space, Q16
	int32_t sx, sy; // screen, Q16: valid when out == 0
	uint16_t id; // the vertex
	uint8_t frame;
	uint8_t out; // outside which clip planes
};
view_vert vcache[vcache_size] EWRAM_BSS;

int32_t cam[3]; // Q16
int32_t cR[3], cD[3], cF[3]; // Q14 right, down, forward
int32_t cam_view[3]; // the camera in view space, Q16
int32_t aR[3], aD[3], aF[3]; // |basis|, to bound a box's extent in view space

// Coverage: per scanline, the sorted runs not yet drawn. n == line_full once the row is done.
constexpr uint8_t line_full = 0xFF;
struct scanline {
	uint8_t n;
	uint8_t s[max_gaps], e[max_gaps];
};
scanline lines[max_rows] IWRAM_DATA;
int lines_left;
bool occ_on; // something is drawn this frame, and occlusion tests are on (occ_wait)

// A face's edges per row: the first pixel column at or right of the edge. 16 bits, for EWRAM's
// 16-bit bus.
int16_t edge_a[max_rows] EWRAM_BSS, edge_b[max_rows] EWRAM_BSS;
pixel * fb;

// ---------------------------------------------------------------------------------------------

// 1/x for 0 < x < 2^31, as r / 2^sh with r in [2^30, 2^31).
inline int32_t recip(uint32_t x, int * sh) {
	int n = 0;
	if (x < (1u << 15)) {
		x <<= 16;
		n += 16;
	}
	if (x < (1u << 23)) {
		x <<= 8;
		n += 8;
	}
	if (x < (1u << 27)) {
		x <<= 4;
		n += 4;
	}
	if (x < (1u << 29)) {
		x <<= 2;
		n += 2;
	}
	if (x < (1u << 30)) {
		x <<= 1;
		n += 1;
	}
	uint32_t i = (x >> 22) - 256;
	uint32_t f = (x >> 8) & 0x3FFF;
	int32_t a = recip_tab[i], b = recip_tab[i + 1];
	*sh = 61 - n;
	return a - static_cast<int32_t>((static_cast<uint64_t>(static_cast<uint32_t>(a - b)) * f) >> 14);
}

// recip out of line, for where it is not hot (a clip, an occlusion test, a face's setup): one
// copy of it there leaves IWRAM room.
NOINLINE int32_t recip_call(uint32_t x, int * sh) { return recip(x, sh); }

inline int64_t shift_right(int64_t v, int s) { return s >= 0 ? v >> s : v << -s; }

inline int bitlen64(uint64_t v) {
	int n = 0;
	if (v >> 32) {
		v >>= 32;
		n += 32;
	}
	if (v >> 16) {
		v >>= 16;
		n += 16;
	}
	if (v >> 8) {
		v >>= 8;
		n += 8;
	}
	if (v >> 4) {
		v >>= 4;
		n += 4;
	}
	if (v >> 2) {
		v >>= 2;
		n += 2;
	}
	if (v >> 1) {
		v >>= 1;
		n += 1;
	}
	return n + static_cast<int>(v);
}

// a x + b y + c, wrapping (the total fits in int32 even when a term does not).
inline int32_t lin(int32_t a, int x, int32_t b, int y, int32_t c) {
	return static_cast<int32_t>(static_cast<uint32_t>(a) * static_cast<uint32_t>(x) +
	                            static_cast<uint32_t>(b) * static_cast<uint32_t>(y) + static_cast<uint32_t>(c));
}

inline int32_t sinq(int a) { return sin_q14[a & 1023]; }
inline int32_t cosq(int a) { return sin_q14[(a & 1023) + 256]; }

inline int32_t dot_q14(const int32_t * a, const int32_t * b, int shift) {
	return static_cast<int32_t>(
	    (static_cast<int64_t>(a[0]) * b[0] + static_cast<int64_t>(a[1]) * b[1] + static_cast<int64_t>(a[2]) * b[2]) >>
	    shift);
}

// ---------------------------------------------------------------------------------------------
// Faces

// How a face draws: perspective spans, or affine (texture coordinates linear in screen space);
// either with one colormap, or with mode_fog, one a segment, as the fog varies along a span.
constexpr uint8_t mode_persp = 0, mode_affine = 1, mode_fog = 2;

struct active_face {
	const map::face * f;
	bool ready;
	uint8_t mode;
	uint8_t level; // the fog level of the whole face, unless mode_fog
	// Affine: u(x, y) = au x + bu y + cu, Q16 texels; duv is au and av packed.
	int32_t au, bu, cu, av, bv, cv;
	uint32_t duv;
	// Gradients: value at (x, y) = A x + B y + C.
	int32_t qa, qb, qc;
	int32_t ua, ub, uc, va, vb, vc;
	int ushift, vshift; // extra shift turning Pu * recip(Q) into Q16 texels
	const uint8_t * tex;
	const uint8_t * cmap;
	int32_t fa, fb, fc; // mode_fog: the fog value at (x, y), fa x + fb y + fc
	int bx0, by0, bx1, by1; // screen bounds
	int n; // polygon vertices, in sv and pv
#ifdef RENDER_DEPTH
	// The depth (see render.h) at (x, y), times 256: wa x + wb y + wc.
	int32_t wa, wb;
	int64_t wc;
#else
	bool flat; // flat_size or less: setup_flat
	int near_row; // from this row on, there can be ground nearer than some of it
#endif
#ifdef RENDER_LIGHT
	const map::light_map * lm; // its lightmap, or null: cmap is its one row
	int32_t ubase, vbase; // u and v here are the texel coordinates less these (Q16, wrapped)
#endif
};

active_face cur;

// Colormap rows for fog level `level` (0: none) at light `light`.
inline const uint8_t * cmap_for(int level, int light) {
	return level ? fogmaps + ((level - 1) * map::light_levels + light) * 256 : colormap + light * 256;
}

// The fog level for a fog value, g / z - c in steps of 2^fog_bin_bits. A face's depths and a
// span's segments both come here, so they agree.
inline int fog_level(int32_t v) {
	int b = v >> fog_bin_bits;
	return fog_bin_level[b < 0 ? 0 : b > fog_bins ? fog_bins : b];
}

// The high word of a b: a b / 2^32.
inline int32_t mul_hi(int32_t a, int32_t b) { return static_cast<int32_t>((static_cast<int64_t>(a) * b) >> 32); }

// The fog level at view depth z (Q16, at least near_z, so sh >= 48): g 2^16 / z - c, with
// 1 / z = r / 2^sh.
COLD int fog_level_z(int32_t z) {
	int sh;
	int32_t r = recip_call(static_cast<uint32_t>(z), &sh);
	return fog_level((mul_hi(fog_g, r) >> (sh - 48)) - fog_c);
}

// r'.x is ray_kx() x - ray_x0(): (x + 1/2 - width / 2) / (width / 2), times 240.
inline int ray_kx() { return 480 / width; }
inline int ray_x0() { return 240 - 240 / width; }
// The horizontal focal length, in columns.
inline int focal_x() { return width / 2; }

// r'.y at row 0.
inline int ray_y0() { return ky / 2 - ky * cy; } // ky (1/2 - cy); ky is even

// The face's plane in view space, for F.qa, qb, qc (see "Texturing" above), with n' = -n in
// view space in np, Q21. Returns d' = n.cam - d, Q16, which is > 0 for a face we can see.
inline int32_t face_plane(active_face & F, int32_t * np) {
	const map::face & f = *F.f;
	const map::plane & p = planes[f.plane];
	// World plane, oriented the way the face points.
	int32_t nw[3] = { p.n[0], p.n[1], p.n[2] };
	int32_t dw = p.dist;
	if (f.side) {
		nw[0] = -nw[0];
		nw[1] = -nw[1];
		nw[2] = -nw[2];
		dw = -dw;
	}
	int32_t dp = dot_q14(nw, cam, 30) - dw;
	np[0] = -dot_q14(nw, cR, 23);
	np[1] = -dot_q14(nw, cD, 23);
	np[2] = -dot_q14(nw, cF, 23);
	F.qa = ray_kx() * np[0];
	F.qb = ky * np[1];
	F.qc = -ray_x0() * np[0] + ray_y0() * np[1] + 240 * np[2];
	return dp < 1 ? 1 : dp;
}

// mode_fog: the fog value g / z - c on screen, fa x + fb y + fc. As 1 / z = Q / (7680 dp)
// (Q as qa, qb, qc), it is Q k / dp - c, with k = g / 7680 (under 2^17); and as 1 / dp is
// r / 2^sh, k / dp is m / 2^(sh - 17) with m = k r >> 17, under 2^31. With sh - 17 under 32 (dp
// under 4 units: the camera all but in the face's plane, so seeing it edge on), the face takes
// its far end's fog throughout instead.
//
// over_z: 7680 k / z (k under 2^17) over the plane of F at dp, as out[0] x + out[1] y + out[2];
// false if edge on.
NOINLINE bool over_z(const active_face & F, int32_t dp, uint32_t k, int32_t (&out)[3]) {
	int sh;
	const int32_t r = recip_call(static_cast<uint32_t>(dp), &sh);
	const int32_t m = static_cast<int32_t>((static_cast<uint64_t>(k) * static_cast<uint32_t>(r)) >> 17);
	const int s = sh - 17 - 32;
	if (s < 0)
		return false;
	out[0] = mul_hi(F.qa, m) >> s;
	out[1] = mul_hi(F.qb, m) >> s;
	out[2] = mul_hi(F.qc, m) >> s;
	return true;
}

COLD void setup_fog(active_face & F, int32_t dp) {
	int32_t p[3];
	if (!over_z(F, dp, fog_k, p)) {
		F.mode &= ~mode_fog;
		return;
	}
	F.fa = p[0];
	F.fb = p[1];
	F.fc = p[2] - fog_c;
}

// The same for an affine face, which has no use for its plane otherwise.
COLD void setup_fog_affine(active_face & F) {
	int32_t np[3];
	setup_fog(F, face_plane(F, np));
}

#ifdef RENDER_LIGHT
// The face's lightmap, if it has one, and where its texel coordinates wrap: the spans' u and v
// (Q16) are the face's own less ubase and vbase.
COLD void setup_light(active_face & F) {
	const map::face & f = *F.f;
	F.lm = light_on && lightmaps && lightmaps[&f - faces].w ? &lightmaps[&f - faces] : nullptr;
	if (!F.lm)
		return;
	constexpr uint32_t repeat = (64u << 16) - 1; // as setup_face wraps u0
	F.ubase = static_cast<int32_t>(static_cast<uint32_t>(dot_q14(f.s, cam, 24) + f.soff) & ~repeat);
	F.vbase = static_cast<int32_t>(static_cast<uint32_t>(dot_q14(f.t, cam, 24) + f.toff) & ~repeat);
}
#endif

#ifdef RENDER_DEPTH
// The face's depth gradients. As 1 / z = Q / (7680 dp) (see setup_fog), depth_k / z times 256
// is Q depth_k 256 / (7680 dp). Its own copy of the plane: setup_face rescales F's q gradients.
COLD void setup_depth(active_face & F) {
	active_face T;
	T.f = F.f;
	int32_t np[3];
	const int64_t den = 7680 * static_cast<int64_t>(face_plane(T, np));
	F.wa = static_cast<int32_t>((static_cast<int64_t>(T.qa) * depth_k * 256) / den);
	F.wb = static_cast<int32_t>((static_cast<int64_t>(T.qb) * depth_k * 256) / den);
	F.wc = (static_cast<int64_t>(T.qc) * depth_k * 256) / den;
}

// The depths of [x0, x1) of row y, clamped to 16 bits: at the near plane's edge a pixel's
// centre can be a little nearer than the clipped polygon's vertices.
NOINLINE void write_depth(const active_face & F, int y, int x0, int x1) {
	int32_t w = static_cast<int32_t>(static_cast<int64_t>(F.wa) * x0 + static_cast<int64_t>(F.wb) * y + F.wc);
	uint16_t * d = zbuf + y * width + x0;
	for (int n = x1 - x0; n > 0; n--, w += F.wa) {
		int32_t v = w >> 8;
		*d++ = static_cast<uint16_t>(v < 0 ? 0 : v > 65535 ? 65535 : v);
	}
}
#else
// The face write_near last wrote: near_k / z at (x, y) is p[0] x + p[1] y + p[2], Q12; edge on, it
// counts as near.
struct near_face_of {
	const map::face * f; // null: none yet this frame
	int32_t p[3];
} near_face;

NOINLINE void setup_near(const map::face * f) {
	active_face T;
	T.f = near_face.f = f;
	int32_t np[3];
	const int32_t dp = face_plane(T, np);
	if (!over_z(T, dp, (near_k << 12) / 7680, near_face.p)) {
		near_face.p[0] = near_face.p[1] = 0;
		near_face.p[2] = 255 << 12;
	}
}

// near_w's cells for [x0, x1) of row y, which the ground can reach (active_face::near_row).
NOINLINE void write_near(const map::face * f, int y, int x0, int x1) {
	if (near_face.f != f)
		setup_near(f);
	const int32_t a = near_face.p[0];
	int32_t w = lin(a, x0, near_face.p[1], y, near_face.p[2]) + (1 << 12);
	uint8_t * d = near_w + (y >> 2) * near_stride + (x0 >> 2);
	uint8_t * const end = near_w + (y >> 2) * near_stride + ((x1 - 1) >> 2) + 1;
	int low = far_w;
	for (; d < end; d++, w += 4 * a) {
		const int v = w < 1 << 12 ? 1 : w >= 255 << 12 ? 255 : w >> 12;
		*d = static_cast<uint8_t>(v);
		low = v < low ? v : low;
	}
	far_w = static_cast<uint8_t>(low);
}
#endif

COLD void setup_face(active_face & F) {
	const map::face & f = *F.f;
	int32_t np[3];
	int32_t dp = face_plane(F, np);
	const int ry0 = ray_y0();
	F.tex = texdata + textures[f.tex].offset;
#ifdef RENDER_LIGHT
	setup_light(F);
	F.cmap = cmap_for(F.level, F.lm ? 0 : f.light);
#else
	F.cmap = cmap_for(F.level, f.light);
#endif
	if (F.mode & mode_fog)
		setup_fog(F, dp);

	for (int axis = 0; axis < 2; axis++) {
		const int32_t * s = axis ? f.t : f.s;
		int32_t off = axis ? f.toff : f.soff;
		// s in view space (Q24), and u at the camera (Q16), wrapped to one 64-texel repeat.
		int32_t sv[3] = { dot_q14(s, cR, 14), dot_q14(s, cD, 14), dot_q14(s, cF, 14) };
		int32_t u0 = static_cast<int32_t>(static_cast<uint32_t>(dot_q14(s, cam, 24) + off) & ((64u << 16) - 1));
		// Pu coefficients per axis of r', Q32.
		int64_t k[3];
		for (int i = 0; i < 3; i++)
			k[i] = (static_cast<int64_t>(dp) * sv[i] + ((static_cast<int64_t>(u0) * np[i]) << 3)) >> 8;
		int64_t A = ray_kx() * k[0], B = ky * k[1], C = -ray_x0() * k[0] + ry0 * k[1] + 240 * k[2];
		// Scale into int32 with headroom over the face's screen bounds.
		uint64_t m = 0;
		for (int c = 0; c < 4; c++) {
			int64_t v = A * (c & 1 ? F.bx1 : F.bx0) + B * (c & 2 ? F.by1 : F.by0) + C;
			uint64_t av = static_cast<uint64_t>(v < 0 ? -v : v);
			if (av > m)
				m = av;
		}
		int su = bitlen64(m) - 29;
		int32_t a = static_cast<int32_t>(shift_right(A, su)), b = static_cast<int32_t>(shift_right(B, su)),
		        c = static_cast<int32_t>(shift_right(C, su));
		// U16 = Pu_int * 2^(su+5) / Q_int.
		if (axis) {
			F.va = a;
			F.vb = b;
			F.vc = c;
			F.vshift = su + 5;
		} else {
			F.ua = a;
			F.ub = b;
			F.uc = c;
			F.ushift = su + 5;
		}
	}
	F.ready = true;
	stats.faces_drawn++;
}

inline int32_t tex_coord(int32_t p, int32_t r, int sh, int extra) {
	int64_t v = static_cast<int64_t>(p) * r;
	int s = sh - extra;
	if (s >= 32) // in practice always (32 to 41): the high word alone
		return static_cast<int32_t>(v >> 32) >> (s - 32);
	return static_cast<int32_t>(shift_right(v, s));
}

// Texture coordinates packed in one register: u in the high half and v in the low, each as
// 6.10 fixed point over a 64-texel repeat. One add steps both; a carry out of v nudges u by
// 1/1024 of a texel, which is invisible.
inline uint32_t pack_uv(int32_t u16, int32_t v16) {
	return (static_cast<uint32_t>(u16 >> 6) << 16) | (static_cast<uint32_t>(v16 >> 6) & 0xFFFF);
}
inline uint32_t pack_step(int32_t du16, int32_t dv16) {
	return (static_cast<uint32_t>(du16 >> 6) << 16) + static_cast<uint32_t>(dv16 >> 6);
}

// The row mask is in a register (texmask, hidden from the optimiser), so that ARM can mask and
// shift in one instruction: and r, mask, uv, lsr #4.
#define TEXEL(uv) tex[(((uv) >> 4) & texmask) | ((uv) >> 26)]
#define TEXMASK \
	uint32_t texmask = 0xFC0; \
	asm("" : "+r"(texmask))
#define PIXEL(i) \
	{ \
		uint32_t c = cm[TEXEL(uv)]; \
		dst[i] = pixel_of(c); \
		uv += duv; \
	}

// n (> 0) pixels from dst, unrolled: Duff's device into a 16-pixel body. The first pass
// through the body does the n % 16 odd pixels (or all 16). PIXELS_OF draws each with PX(i).
#define PIXELS(n) PIXELS_OF(n, PIXEL)
#define PIXELS_OF(n, PIXEL) \
	do { \
		int iters_ = ((n) + 15) >> 4; \
		int k_ = (n) & 15; \
		if (k_) \
			dst += k_ - 16; \
		switch (k_) { \
			do { \
			case 0: \
				PIXEL(0) \
			case 15: \
				PIXEL(1) \
			case 14: \
				PIXEL(2) \
			case 13: \
				PIXEL(3) \
			case 12: \
				PIXEL(4) \
			case 11: \
				PIXEL(5) \
			case 10: \
				PIXEL(6) \
			case 9: \
				PIXEL(7) \
			case 8: \
				PIXEL(8) \
			case 7: \
				PIXEL(9) \
			case 6: \
				PIXEL(10) \
			case 5: \
				PIXEL(11) \
			case 4: \
				PIXEL(12) \
			case 3: \
				PIXEL(13) \
			case 2: \
				PIXEL(14) \
			case 1: \
				PIXEL(15) \
				dst += 16; \
			} while (--iters_ > 0); \
		} \
	} while (0)

#if defined(__arm__) && SEG_SHIFT == 4
// The same span in ARM (span_arm.s): returns 0 once drawn, or 1, having drawn nothing, for a
// span it leaves to the C below (none on the test maps), which then lives in ROM.
#define SPAN_ARM 1
static_assert(offsetof(active_face, qa) == 36 && offsetof(active_face, ua) == 48 && offsetof(active_face, va) == 60 &&
                  offsetof(active_face, ushift) == 72 && offsetof(active_face, vshift) == 76 &&
                  offsetof(active_face, tex) == 80 && offsetof(active_face, cmap) == 84,
              "span_arm.s reads active_face at fixed offsets");
extern "C" int span_arm(active_face * F, int y, int x0, int x1);
#define SPAN_C COLD
#else
#define SPAN_C NOINLINE
#endif

// u and v (Q16 texels) at the ends of a perspective span's nseg segments from x0, n pixels: at
// x0 + k seg_len, and the last at x0 + n.
inline void seg_coords(const active_face & F, int y, int x0, int n, int nseg, int32_t * us, int32_t * vs) {
	int32_t q = lin(F.qa, x0, F.qb, y, F.qc);
	int32_t pu = lin(F.ua, x0, F.ub, y, F.uc);
	int32_t pv = lin(F.va, x0, F.vb, y, F.vc);
	const int32_t qa = static_cast<int32_t>(static_cast<uint32_t>(F.qa) << SEG_SHIFT),
	              ua = static_cast<int32_t>(static_cast<uint32_t>(F.ua) << SEG_SHIFT),
	              va = static_cast<int32_t>(static_cast<uint32_t>(F.va) << SEG_SHIFT);
	const int ush = F.ushift, vsh = F.vshift;
	const int rem = n - (nseg - 1) * seg_len;
	for (int k = 0;; k++) {
		int sh;
		int32_t r = recip(q > 0 ? static_cast<uint32_t>(q) : 1u, &sh);
		us[k] = tex_coord(pu, r, sh, ush);
		vs[k] = tex_coord(pv, r, sh, vsh);
		if (k == nseg)
			break;
		if (k + 1 < nseg) {
			q = lin(qa, 1, 0, 0, q);
			pu = lin(ua, 1, 0, 0, pu);
			pv = lin(va, 1, 0, 0, pv);
		} else {
			q = lin(F.qa, rem, 0, 0, q);
			pu = lin(F.ua, rem, 0, 0, pu);
			pv = lin(F.va, rem, 0, 0, pv);
		}
	}
}

SPAN_C void draw_span_c(active_face & F, int y, int x0, int x1) {
	const int n = x1 - x0;
	const int nseg = (n + seg_len - 1) >> SEG_SHIFT;
	int32_t us[max_width / seg_len + 2], vs[max_width / seg_len + 2];
	seg_coords(F, y, x0, n, nseg, us, vs);
	pixel * dst = fb + y * width + x0;
	const uint8_t * tex = F.tex;
	const uint8_t * cm = F.cmap;
	TEXMASK;
	int left = n;
	for (int k = 0; k < nseg; k++) {
		uint32_t uv = pack_uv(us[k], vs[k]);
		uint32_t duv;
		int len;
		if (left >= seg_len) {
			len = seg_len;
			duv = pack_step((us[k + 1] - us[k]) >> SEG_SHIFT, (vs[k + 1] - vs[k]) >> SEG_SHIFT);
		} else {
			len = left;
			int32_t inv = inv_len[left];
			duv = pack_step(static_cast<int32_t>((static_cast<int64_t>(us[k + 1] - us[k]) * inv) >> 16),
			                static_cast<int32_t>((static_cast<int64_t>(vs[k + 1] - vs[k]) * inv) >> 16));
		}
		left -= len;
		PIXELS(len);
	}
}

#ifdef SPAN_ARM
inline void draw_span(active_face & F, int y, int x0, int x1) {
	if (span_arm(&F, y, x0, x1) != 0)
		draw_span_c(F, y, x0, x1);
}
#else
#define draw_span draw_span_c
#endif

#ifdef RENDER_LIGHT
// The light at u, v (Q16 texels, as the spans have them), bilinear between the four luxels round
// it: its level, Q8 (its colormap row << 8, and a fraction).
inline int32_t light_at(const active_face & F, int32_t u, int32_t v) {
	const map::light_map & m = *F.lm;
	int32_t lu = static_cast<int32_t>((static_cast<int64_t>(u + F.ubase - m.u0) * m.su) >> 16);
	int32_t lv = static_cast<int32_t>((static_cast<int64_t>(v + F.vbase - m.v0) * m.sv) >> 16);
	const int32_t umax = (m.w - 1) << 16, vmax = (m.h - 1) << 16;
	lu = lu < 0 ? 0 : lu > umax ? umax : lu;
	lv = lv < 0 ? 0 : lv > vmax ? vmax : lv;
	const int iu = lu >> 16, iv = lv >> 16;
	const int32_t fu = (lu >> 8) & 0xFF, fv = (lv >> 8) & 0xFF;
	const uint8_t * p = light_bytes + m.offset + iv * m.w + iu;
	const int right = iu + 1 < m.w ? 1 : 0, down = iv + 1 < m.h ? m.w : 0;
	const int32_t top = (p[0] << 8) + (p[right] - p[0]) * fu; // Q8 bytes
	const int32_t bottom = (p[down] << 8) + (p[down + right] - p[down]) * fu;
	return ((top << 8) + (bottom - top) * fv) >> 11; // Q16 bytes, 8 to a level: Q8 levels
}

// A span of a face with a lightmap, perspective or affine: u, v and the light at each segment's
// ends, stepped across it; each pixel takes the colormap row of its light (cmap is row 0).
NOINLINE void draw_span_lit(const active_face & F, int y, int x0, int x1) {
	const int n = x1 - x0;
	const int nseg = (n + seg_len - 1) >> SEG_SHIFT;
	int32_t us[max_width / seg_len + 2], vs[max_width / seg_len + 2], ls[max_width / seg_len + 2];
	if (F.mode & mode_affine)
		for (int k = 0; k <= nseg; k++) {
			const int x = k < nseg ? x0 + k * seg_len : x1;
			us[k] = lin(F.au, x, F.bu, y, F.cu);
			vs[k] = lin(F.av, x, F.bv, y, F.cv);
		}
	else
		seg_coords(F, y, x0, n, nseg, us, vs);
	for (int k = 0; k <= nseg; k++)
		ls[k] = light_at(F, us[k], vs[k]);
	pixel * dst = fb + y * width + x0;
	const uint8_t * tex = F.tex;
	const uint8_t * cm = F.cmap;
	TEXMASK;
	int left = n;
	for (int k = 0; k < nseg; k++) {
		const int len = left >= seg_len ? seg_len : left;
		uint32_t duv;
		int32_t dl;
		if (len == seg_len) {
			duv = pack_step((us[k + 1] - us[k]) >> SEG_SHIFT, (vs[k + 1] - vs[k]) >> SEG_SHIFT);
			dl = (ls[k + 1] - ls[k]) >> SEG_SHIFT;
		} else {
			const int32_t inv = inv_len[len];
			duv = pack_step(static_cast<int32_t>((static_cast<int64_t>(us[k + 1] - us[k]) * inv) >> 16),
			                static_cast<int32_t>((static_cast<int64_t>(vs[k + 1] - vs[k]) * inv) >> 16));
			dl = ((ls[k + 1] - ls[k]) * inv) >> 16;
		}
		left -= len;
		uint32_t uv = pack_uv(us[k], vs[k]);
		int32_t l = ls[k];
#define LIT_PIXEL(i) \
	{ \
		uint32_t c = cm[(l & 0x1F00) | TEXEL(uv)]; \
		dst[i] = pixel_of(c); \
		uv += duv; \
		l += dl; \
	}
		PIXELS_OF(len, LIT_PIXEL);
#undef LIT_PIXEL
	}
}
#endif

// A mode_fog span: each segment takes the fog at its far end (so that a segment reaching the
// far plane is all fog), and each run of segments with the same fog is drawn as one span.
// Segment boundaries stay where they would be in one span, so the texels are the same.
NOINLINE void draw_span_affine(const active_face & F, int y, int x0, int x1);

// The fog of the segment of [x0, x1) from x: the fog value at its far end (it is 1 / z, less
// farther away).
inline int seg_fog(const active_face & F, int y, int x, int x1) {
	int xf = F.fa < 0 ? (x + seg_len < x1 ? x + seg_len : x1) : x;
	return fog_level(lin(F.fa, xf, F.fb, y, F.fc));
}

inline void draw_span_cmap(active_face & F, int y, int x0, int x1, int level) {
#ifdef RENDER_LIGHT
	F.cmap = cmap_for(level, F.lm ? 0 : F.f->light);
	if (F.lm)
		draw_span_lit(F, y, x0, x1);
	else
#else
	F.cmap = cmap_for(level, F.f->light);
#endif
	if (F.mode & mode_affine)
		draw_span_affine(F, y, x0, x1);
	else
		draw_span(F, y, x0, x1);
}

// Where the fog changes along the span (rare): a run of segments at a time. In ROM.
COLD void draw_span_fog_runs(active_face & F, int y, int x0, int x1, int last) {
	int level = seg_fog(F, y, x0, x1);
	int xs = x0;
	for (int x = x0 + seg_len; x <= last; x += seg_len) {
		int lv = seg_fog(F, y, x, x1);
		if (lv != level) {
			draw_span_cmap(F, y, xs, x, level);
			xs = x;
			level = lv;
		}
	}
	draw_span_cmap(F, y, xs, x1, level);
}

// The fog value is linear along the span, so if the first and last segments' fog is the same,
// so is every segment's. Mostly it is.
COLD void draw_span_fog(active_face & F, int y, int x0, int x1) {
	const int last = x0 + ((x1 - x0 - 1) & ~(seg_len - 1)); // the last segment's start
	int level = seg_fog(F, y, x0, x1);
	if (seg_fog(F, y, last, x1) == level)
		draw_span_cmap(F, y, x0, x1, level);
	else
		draw_span_fog_runs(F, y, x0, x1, last);
}

// --- affine faces ------------------------------------------------------------------------
//
// When a face's depth hardly varies across it, its texture coordinates are close to linear in
// screen space, and a span needs no division at all. The error of the linear fit grows with
// the face's depth ratio and its size on screen; faces whose estimate is at most affine_err
// pixels are drawn this way. u and v are exact at three of the polygon's vertices.

struct view_pos {
	int32_t x, y, z; // view space, Q16
};
struct screen_pos {
	int32_t x, y; // screen, Q16
};
screen_pos sv[max_poly]; // the face being drawn: screen positions
view_pos pv[max_poly]; // and view-space positions

constexpr int affine_err = 2;

// Fit a + b x + c y through three (x, y, value) points: x, y in Q16 pixels, values Q16.
// Returns false if the points are (nearly) collinear.
bool fit_plane(const screen_pos * p, const int32_t * val, int32_t * A, int32_t * B, int32_t * C) {
	int32_t dx1 = (p[1].x - p[0].x) >> 12, dy1 = (p[1].y - p[0].y) >> 12; // Q4
	int32_t dx2 = (p[2].x - p[0].x) >> 12, dy2 = (p[2].y - p[0].y) >> 12;
	int32_t det = dx1 * dy2 - dx2 * dy1; // Q8
	if (det > -64 && det < 64)
		return false; // under 1/4 px^2
	int64_t du1 = val[1] - val[0], du2 = val[2] - val[0];
	int64_t na = du1 * dy2 - du2 * dy1, nb = du2 * dx1 - du1 * dx2; // Q20
	bool neg = det < 0;
	int sh;
	int32_t r = recip_call(static_cast<uint32_t>(neg ? -det : det), &sh);
	// value per pixel, Q16: n * 2^4 / det
	auto solve = [&](int64_t num) -> int32_t {
		int64_t a = num < 0 ? -num : num;
		int m = 0;
		while ((a >> m) >= (1ll << 31))
			m++;
		int64_t q = static_cast<int64_t>(static_cast<int32_t>(num >> m)) * r;
		int32_t res = static_cast<int32_t>(q >> (sh - 4 - m));
		return neg ? -res : res;
	};
	*A = solve(na);
	*B = solve(nb);
	// At pixel centres: value(x, y) = A x + B y + C with x, y integers.
	*C =
	    val[0] - static_cast<int32_t>(
	                 (static_cast<int64_t>(*A) * (p[0].x - 32768) + static_cast<int64_t>(*B) * (p[0].y - 32768)) >> 16);
	return true;
}

#ifndef RENDER_DEPTH
// A face this few pixels across, each way, is drawn in its texture's average colour: near enough at
// that size, and most of what a small face costs is setting its texture up.
constexpr int flat_size = 8;
uint8_t flat_texel[max_textures] EWRAM_BSS; // by texture: a palette index

COLD void find_flat_texels(int count) {
	for (int t = 0; t < count; t++) {
		const uint8_t * p = texdata + textures[t].offset;
		uint32_t sum[3] = {};
		for (int i = 0; i < 64 * 64; i += 3) {
			const uint16_t c = pal[p[i]];
			for (int k = 0; k < 3; k++)
				sum[k] += (c >> (5 * k)) & 31;
		}
		int32_t mean[3]; // times 8
		for (int k = 0; k < 3; k++)
			mean[k] = static_cast<int32_t>(sum[k] / 171);
		uint32_t best = ~0u;
		for (int i = 1; i < 256; i++) { // not 0: undrawn
			uint32_t d = 0;
			for (int k = 0; k < 3; k++) {
				const int32_t e = mean[k] - ((pal[i] >> (5 * k)) & 31) * 8;
				d += static_cast<uint32_t>(e * e);
			}
			if (d < best) {
				best = d;
				flat_texel[t] = static_cast<uint8_t>(i);
			}
		}
	}
}

COLD void find_gone_depths() {
	for (int i = 0; i < num_faces; i++) {
		const uint16_t * fv = faceverts + faces[i].firstvert;
		int32_t most = 0, next = 0;
		for (int a = 0; a < 3; a++) {
			int32_t lo = INT32_MAX, hi = INT32_MIN;
			for (int k = 0; k < faces[i].numverts; k++) {
				const int32_t c = verts[fv[k] * 3 + a] >> 16;
				lo = c < lo ? c : lo;
				hi = c > hi ? c : hi;
			}
			const int32_t side = hi - lo + 1;
			next = side > most ? most : side > next ? side : next;
			most = side > most ? side : most;
		}
		const int32_t speck = most * 2 * focal_x() / speck_halves, hair = next * 2 * focal_x() / hair_halves;
		int32_t z = speck < hair ? speck : hair;
		z >>= gone_bits;
		face_gone[i] = static_cast<uint8_t>(z < 254 ? z : 255);
	}
}

COLD void setup_flat(active_face & F) {
	const map::face & f = *F.f;
	F.mode = mode_affine;
	F.au = F.bu = F.cu = F.av = F.bv = F.cv = 0;
	F.duv = 0;
	F.tex = &flat_texel[f.tex];
	F.cmap = cmap_for(F.level, f.light);
	F.ready = true;
	stats.faces_drawn++;
	stats.faces_affine++;
}
#endif

NOINLINE bool setup_affine(active_face & F, int n) {
	const map::face & f = *F.f;
	int idx[3] = { 0, n / 3, (2 * n) / 3 };
	screen_pos p[3];
	int32_t uv[2][3];
	for (int axis = 0; axis < 2; axis++) {
		const int32_t * s = axis ? f.t : f.s;
		int32_t off = axis ? f.toff : f.soff;
		int32_t svv[3] = { dot_q14(s, cR, 14), dot_q14(s, cD, 14), dot_q14(s, cF, 14) }; // Q24
		int32_t u0 = static_cast<int32_t>(static_cast<uint32_t>(dot_q14(s, cam, 24) + off) & ((64u << 16) - 1));
		for (int k = 0; k < 3; k++) {
			const view_pos & c = pv[idx[k]];
			int32_t q[3] = { c.x, c.y, c.z };
			uv[axis][k] = dot_q14(svv, q, 24) + u0;
		}
	}
	for (int k = 0; k < 3; k++)
		p[k] = sv[idx[k]];
	if (!fit_plane(p, uv[0], &F.au, &F.bu, &F.cu))
		return false;
	if (!fit_plane(p, uv[1], &F.av, &F.bv, &F.cv))
		return false;
	F.duv = pack_step(F.au, F.av);
	F.tex = texdata + textures[f.tex].offset;
#ifdef RENDER_LIGHT
	setup_light(F);
	F.cmap = cmap_for(F.level, F.lm ? 0 : f.light);
#else
	F.cmap = cmap_for(F.level, f.light);
#endif
	if (F.mode & mode_fog)
		setup_fog_affine(F);
	F.ready = true;
	stats.faces_drawn++;
	stats.faces_affine++;
	return true;
}

NOINLINE void draw_span_affine(const active_face & F, int y, int x0, int x1) {
	uint32_t uv = pack_uv(lin(F.au, x0, F.bu, y, F.cu), lin(F.av, x0, F.bv, y, F.cv));
	const uint32_t duv = F.duv;
	const uint8_t * tex = F.tex;
	const uint8_t * cm = F.cmap;
	pixel * dst = fb + y * width + x0;
	TEXMASK;
	PIXELS(x1 - x0);
}

// Draw [a, b) of row y where nothing nearer has drawn yet, and mark it drawn.
inline void cover(active_face & F, int y, int a, int b) {
	scanline & L = lines[y];
	int n = L.n;
	for (int i = 0; i < n; i++) {
		int gs = L.s[i], ge = L.e[i];
		if (ge <= a)
			continue;
		if (gs >= b)
			break;
		int s = a > gs ? a : gs, e = b < ge ? b : ge;
		TICK(prof_cover);
		if (!F.ready) {
#ifndef RENDER_DEPTH
			if (F.flat)
				setup_flat(F);
			else
#endif
			if (!(F.mode & mode_affine) || !setup_affine(F, F.n)) {
				F.mode &= ~mode_affine;
				setup_face(F);
			}
#ifdef RENDER_DEPTH
			if (depth_on)
				setup_depth(F);
#endif
			TICK(prof_setup);
			occ_on = !occ_wait;
		}
#ifdef RENDER_LIGHT
		if (F.lm && !(F.mode & mode_fog))
			draw_span_lit(F, y, s, e);
		else
#endif
		if (F.mode == mode_persp)
			draw_span(F, y, s, e);
		else if (F.mode == mode_affine)
			draw_span_affine(F, y, s, e);
		else
			draw_span_fog(F, y, s, e);
#ifdef RENDER_DEPTH
		if (depth_on)
			write_depth(F, y, s, e);
#else
		if (y >= F.near_row)
			write_near(F.f, y, s, e);
#endif
		if (profile_built && profile) { // counted only when profiling: this is hot
			stats.spans++;
			stats.pixels += e - s;
			if (!(F.mode & mode_affine))
				stats.segments += (e - s + seg_len - 1) >> SEG_SHIFT;
			TICK(prof_span);
		}
		if (a <= gs) {
			if (b >= ge) { // gap filled
				for (int j = i + 1; j < n; j++) {
					L.s[j - 1] = L.s[j];
					L.e[j - 1] = L.e[j];
				}
				n--;
				i--;
			} else {
				L.s[i] = static_cast<uint8_t>(b); // left part filled
			}
		} else if (b >= ge) {
			L.e[i] = static_cast<uint8_t>(a); // right part filled
		} else { // middle filled: split
			if (n < max_gaps) {
				for (int j = n; j > i + 1; j--) {
					L.s[j] = L.s[j - 1];
					L.e[j] = L.e[j - 1];
				}
				L.s[i + 1] = static_cast<uint8_t>(b);
				L.e[i + 1] = static_cast<uint8_t>(ge);
				n++;
			}
			L.e[i] = static_cast<uint8_t>(a);
			i++;
		}
	}
	if (n == 0) {
		n = line_full;
		lines_left--;
	}
	L.n = static_cast<uint8_t>(n);
}

// Cover rows [y, ye) of the face between its edges. Not inlined: in draw_face, the row loop
// competes for registers with everything draw_face keeps.
NOINLINE void cover_rows(active_face & F, int y, int ye) {
	for (; y < ye; y++) {
		if (lines[y].n == line_full)
			continue;
		int a = edge_a[y], b = edge_b[y];
		int xs = a < b ? a : b, xe = a < b ? b : a;
		if (xs < 0)
			xs = 0;
		if (xe > width)
			xe = width;
		if (xs < xe)
			cover(F, y, xs, xe);
	}
}

// --- clipping and projection -------------------------------------------------------------------

// Signed distance to clip plane k (inside >= 0). 0 near, 1 left, 2 right, 3 top, 4 bottom, 5 far.
inline int64_t plane_dist(const view_pos & v, int k) {
	switch (k) {
	case 0:
		return static_cast<int64_t>(v.z) - near_z;
	case 1:
		return static_cast<int64_t>(v.z) + v.x;
	case 2:
		return static_cast<int64_t>(v.z) - v.x;
	case 3:
		return static_cast<int64_t>(cy) * v.z + static_cast<int64_t>(fy) * v.y;
	case 4:
		return static_cast<int64_t>(cb) * v.z - static_cast<int64_t>(fy) * v.y;
	default:
		return static_cast<int64_t>(far_z) - v.z;
	}
}

NOINLINE int clip_poly(const view_pos * in, int n, view_pos * out, int k) {
	int m = 0;
	for (int i = 0; i < n; i++) {
		const view_pos & a = in[i];
		const view_pos & b = in[i + 1 == n ? 0 : i + 1];
		int64_t da = plane_dist(a, k), db = plane_dist(b, k);
		if (da >= 0)
			out[m++] = a;
		if ((da >= 0) != (db >= 0)) {
			int64_t num = da, den = da - db;
			if (den < 0) {
				num = -num;
				den = -den;
			}
			while (den >= (1ll << 30)) {
				den >>= 1;
				num >>= 1;
			}
			int sh;
			int32_t r = recip_call(static_cast<uint32_t>(den > 0 ? den : 1), &sh);
			int32_t t = static_cast<int32_t>((num * r) >> (sh - 16)); // Q16, 0..1
			view_pos c;
			c.x = a.x + static_cast<int32_t>((static_cast<int64_t>(b.x - a.x) * t) >> 16);
			c.y = a.y + static_cast<int32_t>((static_cast<int64_t>(b.y - a.y) * t) >> 16);
			c.z = a.z + static_cast<int32_t>((static_cast<int64_t>(b.z - a.z) * t) >> 16);
			if (m < max_poly)
				out[m++] = c;
		}
	}
	return m;
}

inline void project(int32_t x, int32_t y, int32_t z, int32_t * sx, int32_t * sy) {
	int sh;
	int32_t r = recip(static_cast<uint32_t>(z > 0 ? z : 1), &sh);
	int32_t xz = static_cast<int32_t>((static_cast<int64_t>(x) * r) >> (sh - 16));
	int32_t yz = static_cast<int32_t>((static_cast<int64_t>(y) * r) >> (sh - 16));
	*sx = (focal_x() << 16) + focal_x() * xz;
	*sy = (cy << 16) + fy * yz;
}

void transform(int vi, view_vert & out) {
	const int32_t * p = verts + vi * 3;
	// In 32 bits: the vertex in 1/16 units (Q4) against the Q14 basis, less the camera's view
	// position, worked out once a frame. A vertex within 4,096 units on each axis (GoldSrc's
	// limit; convert.py checks) keeps each sum under 2^31, however far the camera is.
	int32_t q[3] = { p[0] >> 12, p[1] >> 12, p[2] >> 12 };
	out.x = ((q[0] * cR[0] + q[1] * cR[1] + q[2] * cR[2]) >> 2) - cam_view[0];
	out.y = ((q[0] * cD[0] + q[1] * cD[1] + q[2] * cD[2]) >> 2) - cam_view[1];
	out.z = ((q[0] * cF[0] + q[1] * cF[1] + q[2] * cF[2]) >> 2) - cam_view[2];
	// Outside which clip planes (bit k: plane_dist(k) < 0), written out: as a loop over
	// plane_dist the compiler keeps the switch.
	// In 32 bits, the rows' planes less 8 bits of the depths: |z| and |y| are under 2^14 units.
	const int32_t z = out.z, zy = cy * (out.z >> 8), zb = cb * (out.z >> 8), yy = fy * (out.y >> 8);
	uint8_t o = (out.z < near_z) | (z + out.x < 0) << 1 | (z - out.x < 0) << 2 | (zy + yy < 0) << 3 | (zb < yy) << 4 |
	            (out.z > far_z) << 5;
	out.out = o;
	if (!o)
		project(out.x, out.y, out.z, &out.sx, &out.sy);
	out.id = static_cast<uint16_t>(vi);
	out.frame = frame;
}

// Vertex vi in view space, transformed if this frame hasn't yet, or if another vertex has taken
// its slot since. Read a vertex's fields before asking for the next: the next can take the slot.
inline const view_vert & view_vertex(int vi) {
	view_vert & v = vcache[vi & (vcache_size - 1)];
	if (v.frame != frame || v.id != vi)
		transform(vi, v);
	return v;
}

void edge(const screen_pos & p0, const screen_pos & p1) {
	if (p0.y == p1.y)
		return;
	int16_t * dst = p0.y < p1.y ? edge_a : edge_b;
	const screen_pos & top = p0.y < p1.y ? p0 : p1;
	const screen_pos & bot = p0.y < p1.y ? p1 : p0;
	int ys = (top.y + 32767) >> 16, ye = (bot.y + 32767) >> 16;
	if (ys < 0)
		ys = 0;
	if (ye > vh)
		ye = vh;
	if (ys >= ye)
		return;
	int sh;
	int32_t r = recip(static_cast<uint32_t>(bot.y - top.y), &sh);
	int64_t slope = (static_cast<int64_t>(bot.x - top.x) * r) >> (sh - 16); // Q16 px per row
	int64_t x = top.x + (((static_cast<int64_t>(ys) << 16) + 32768 - top.y) * slope >> 16);
	int32_t xi = static_cast<int32_t>(x) + 32767, s = static_cast<int32_t>(slope);
	for (int y = ys; y < ye; y++) {
		dst[y] = static_cast<int16_t>(xi >> 16);
		xi += s;
	}
}

// The first row in [y0, y1) with an undrawn run reaching into columns [x0, x1), or y1 if none.
int first_open_row(int y0, int y1, int x0, int x1) {
	for (int y = y0; y < y1; y++) {
		const scanline & L = lines[y];
		if (L.n == line_full)
			continue;
		for (int i = 0; i < L.n; i++) {
			if (L.e[i] <= x0)
				continue;
			if (L.s[i] >= x1)
				break;
			return y;
		}
	}
	return y1;
}

// Scratch for draw_face, off the stack: IWRAM's stack is small, and the BSP walk recurses.
view_pos clipbuf[2][max_poly] EWRAM_BSS;

NOINLINE void draw_face(int fi) { // not inlined: walk recurses
	stats.faces_tried++;
	const map::face & f = faces[fi];
	int n = f.numverts;
	if (n > max_poly)
		n = max_poly;
	uint8_t all = 0xFF, any = 0;
	const uint16_t * fv = faceverts + f.firstvert;
#ifndef RENDER_DEPTH
	if (view_vertex(fv[0]).z >> (16 + gone_bits) > face_gone[fi]) // a speck or a hair, by its first vertex's depth
		return;
#endif
	for (int k = 0; k < n; k++) {
		const view_vert & v = view_vertex(fv[k]);
		const uint8_t out = v.out;
		all &= out;
		any |= out;
		sv[k].x = v.sx; // valid if no vertex is out
		sv[k].y = v.sy;
	}
	if (all) {
		TICK(prof_face);
		return;
	} // wholly outside one plane
	if (any) {
		view_pos(&buf)[2][max_poly] = clipbuf;
		for (int k = 0; k < n; k++) {
			const view_vert & v = view_vertex(fv[k]);
			buf[0][k] = { v.x, v.y, v.z };
		}
		int cur_buf = 0;
		for (int k = 0; k < 6 && n >= 3; k++) {
			if (!(any & (1 << k)))
				continue;
			n = clip_poly(buf[cur_buf], n, buf[cur_buf ^ 1], k);
			cur_buf ^= 1;
		}
		if (n < 3) {
			TICK(prof_face);
			return;
		}
		for (int k = 0; k < n; k++) {
			const view_pos & c = buf[cur_buf][k];
			project(c.x, c.y, c.z, &sv[k].x, &sv[k].y);
			pv[k] = c;
		}
	}
	int32_t ymin = sv[0].y, ymax = ymin, xmin = sv[0].x, xmax = xmin;
	for (int k = 1; k < n; k++) {
		const int32_t x = sv[k].x, y = sv[k].y;
		if (y < ymin)
			ymin = y;
		if (y > ymax)
			ymax = y;
		if (x < xmin)
			xmin = x;
		if (x > xmax)
			xmax = x;
	}
	int ys = (ymin + 32767) >> 16, ye = (ymax + 32767) >> 16;
	if (ys < 0)
		ys = 0;
	if (ye > vh)
		ye = vh;
	TICK(prof_face);
	if (ys >= ye || (xmin + 32767) >> 16 >= (xmax + 32767) >> 16) // between rows, or columns: no pixel's centre
		return;
	// Skip the edge walk if every row it touches is already drawn under its bounds.
	int y = first_open_row(ys, ye, (xmin >> 16) - 1, (xmax >> 16) + 2);
	if (y == ye) {
		TICK(prof_cover);
		return;
	}
	if (!any) // it may draw: its view positions, which most faces never need
		for (int k = 0; k < n; k++) {
			const view_vert & v = vcache[fv[k] & (vcache_size - 1)];
			pv[k] = { v.x, v.y, v.z };
		}
	int32_t zmin = pv[0].z, zmax = zmin;
	for (int k = 1; k < n; k++) {
		if (pv[k].z < zmin)
			zmin = pv[k].z;
		if (pv[k].z > zmax)
			zmax = pv[k].z;
	}
	for (int k = 0; k < n; k++)
		edge(sv[k], sv[k + 1 == n ? 0 : k + 1]);
	TICK(prof_edge);

	active_face & F = cur;
	F.f = &f;
	F.ready = false;
	F.bx0 = (xmin >> 16) - 1;
	F.bx1 = (xmax >> 16) + 1;
	F.by0 = ys;
	F.by1 = ye;
	F.n = n;
	// Affine error estimate, in pixels: about a quarter of the depth ratio's excess over 1,
	// times the face's size on screen.
	int32_t extent = (xmax - xmin) > (ymax - ymin) ? (xmax - xmin) : (ymax - ymin); // Q16
	// A sky face is one flat colour (map::face_sky), so affine is exact however deep it is.
	const bool sky = f.flags & map::face_sky;
	F.mode =
	    sky || static_cast<int64_t>(zmax - zmin) * (extent >> 8) <= static_cast<int64_t>(zmin) * (4 * affine_err << 8)
	        ? mode_affine
	        : mode_persp;
	// Fog, but not on the sky: it is the fog's colour already. A face whose fog varies across it
	// takes it a segment at a time.
	F.level = 0;
	if (zmax > fog_start_z && !sky) {
		F.level = static_cast<uint8_t>(fog_level_z(zmax));
		if ((zmin > fog_start_z ? fog_level_z(zmin) : 0) != F.level)
			F.mode |= mode_fog;
	}
#ifndef RENDER_DEPTH
	F.flat = xmax - xmin <= flat_size << 16 && ymax - ymin <= flat_size << 16;
	F.near_row = near_on ? ground::reach(zmax) : max_rows;
#endif
	cover_rows(F, y, ye);
	TICK(prof_cover);
}

// --- the tree -------------------------------------------------------------------------------

// The side of plane p that pos (Q16) is on: 0 in front.
COLD int side_exactly(const map::plane & p, const int32_t pos[3]) {
	const int64_t d = ((static_cast<int64_t>(p.n[0]) * pos[0] + static_cast<int64_t>(p.n[1]) * pos[1] +
	                    static_cast<int64_t>(p.n[2]) * pos[2]) >>
	                   30) -
	                  p.dist;
	return d >= 0 ? 0 : 1;
}

// In 32 bits (n Q12, pos Q4: good to 6 units on a map 8,192 across), and exactly if it is close.
inline int side_of(const map::plane & p, const int32_t pos[3]) {
	const int32_t d =
	    (p.n[0] >> 18) * (pos[0] >> 12) + (p.n[1] >> 18) * (pos[1] >> 12) + (p.n[2] >> 18) * (pos[2] >> 12) - p.dist;
	return d > 8 << 16 ? 0 : d < -(8 << 16) ? 1 : side_exactly(p, pos);
}

NOINLINE int leaf_at(const int32_t pos[3]) {
	int n = 0;
	while (n >= 0) {
		const map::node & nd = nodes[n];
		n = nd.children[side_of(planes[nd.plane], pos)];
	}
	return ~n;
}

COLD void mark_leaf(int l) {
	leaf_frame[l] = vis_frame;
	int p = static_cast<uint16_t>(leaves[l].parent);
	while (p != 0xFFFF && p < num_nodes && node_frame[p] != vis_frame) {
		node_frame[p] = vis_frame;
		p = nodes[p].parent;
	}
}

// Marks what the camera's leaf can see, if it isn't marked already.
COLD void mark_visible(int camleaf) {
	if (camleaf == vis_leaf)
		return;
	vis_leaf = camleaf;
	if (++vis_frame == 0) {
		memset(leaf_frame, 0, num_leaves);
		memset(node_frame, 0, num_nodes);
		vis_frame = 1;
	}
	if (camleaf == 0 || leaves[camleaf].visofs < 0) {
		for (int l = 1; l < num_leaves; l++)
			mark_leaf(l);
		return;
	}
	const uint8_t * row = vis + leaves[camleaf].visofs;
	for (int l = 1; l < num_leaves; l++)
		if (row[(l - 1) >> 3] & (1 << ((l - 1) & 7)))
			mark_leaf(l);
	if (leaf_frame[camleaf] != vis_frame)
		mark_leaf(camleaf);
}

// The frustum's planes for boxes, whose corners are whole map units within 4,096: normals to 16
// bits, so that a corner's distance fits in 32, in units of 2^-14 or so. Rounding a normal moves
// a distance by under a unit: slack, which the tests allow for.
struct box_plane {
	int32_t n[3], d;
	uint8_t far[3], near[3]; // the box's corners farthest in and farthest out, as indices into mins, maxs
};
box_plane box_planes[5];
constexpr int32_t box_slack = 1 << 15;

COLD void set_box_planes(const int32_t (&frustum)[5][3]) {
	for (int k = 0; k < 5; k++) {
		box_plane & b = box_planes[k];
		int s = 0;
		for (int i = 0; i < 3; i++)
			while ((frustum[k][i] < 0 ? -frustum[k][i] : frustum[k][i]) >> s > 0x7FFF)
				s++;
		int64_t d = k == 4 ? static_cast<int64_t>(far_z) << 14 : 0; // times 2^30
		for (int i = 0; i < 3; i++) {
			b.n[i] = frustum[k][i] >> s;
			d -= static_cast<int64_t>(b.n[i]) * cam[i];
			b.far[i] = static_cast<uint8_t>(b.n[i] > 0 ? 3 + i : i);
			b.near[i] = static_cast<uint8_t>(b.n[i] > 0 ? i : 3 + i);
		}
		d >>= 16;
		constexpr int32_t most = 1 << 30; // no far plane: always inside
		b.d = d > most ? most : static_cast<int32_t>(d);
	}
}

// Test the box (mins, then maxs) against the frustum's planes in mask (bit k: plane k; 4 is the
// far plane). Returns -1 if it is wholly outside one of them, else mask without the planes it is
// wholly inside: those need no test for anything inside the box.
int box_culled(const int16_t * box, int mask) {
	const box_plane * b = box_planes;
	for (int k = 0; mask >> k; k++, b++) {
		if (!(mask & (1 << k)))
			continue;
		const int32_t n0 = b->n[0], n1 = b->n[1], n2 = b->n[2], d = b->d;
		if (d + n0 * box[b->far[0]] + n1 * box[b->far[1]] + n2 * box[b->far[2]] < -box_slack)
			return -1;
		if (d + n0 * box[b->near[0]] + n1 * box[b->near[1]] + n2 * box[b->near[2]] >= box_slack)
			mask &= ~(1 << k);
	}
	return mask;
}

// Is everything inside the box hidden behind what is already drawn? The box is bounded in view
// space (its centre transformed, its half-size through |basis|), then on screen; it is hidden if
// no row in that rectangle has an undrawn run in its columns. Front to back, everything drawn
// so far is nearer than anything in the box, so a hidden box can be skipped whole. Not inlined:
// in walk it would nearly double the stack each level of the tree takes.
// When a frame's tests find nothing hidden, the next occ_rest frames make none.
constexpr int occ_rest = 7, occ_enough = 4;
uint8_t occ_tests EWRAM_BSS;
NOINLINE bool box_occluded(const int16_t * mins, const int16_t * maxs) {
	occ_tests++;

	int32_t c[3], e[3];
	for (int i = 0; i < 3; i++) {
		c[i] = ((static_cast<int32_t>(mins[i]) + maxs[i]) << 15) - cam[i]; // Q16, from the camera
		e[i] = ((static_cast<int32_t>(maxs[i]) - mins[i]) << 15) + (1 << 16); // half size + 1 unit
	}
	int32_t cz = dot_q14(c, cF, 14), ez = dot_q14(e, aF, 14);
	int32_t z0 = cz - ez, z1 = cz + ez;
	if (z0 < near_z)
		return false; // reaches the camera
	int32_t cx = dot_q14(c, cR, 14), ex = dot_q14(e, aR, 14);
	int32_t cyv = dot_q14(c, cD, 14), ey = dot_q14(e, aD, 14);
	int s0, s1;
	int32_t r0 = recip_call(static_cast<uint32_t>(z0), &s0), r1 = recip_call(static_cast<uint32_t>(z1), &s1);
	auto over = [&](int32_t v, bool nearz) -> int32_t { // v / z in Q16
		return nearz ? static_cast<int32_t>((static_cast<int64_t>(v) * r0) >> (s0 - 16))
		             : static_cast<int32_t>((static_cast<int64_t>(v) * r1) >> (s1 - 16));
	};
	int32_t xlo = cx - ex, xhi = cx + ex, ylo = cyv - ey, yhi = cyv + ey;
	int32_t ax = over(xlo, xlo < 0), bx = over(xhi, xhi >= 0);
	int32_t ay = over(ylo, ylo < 0), by = over(yhi, yhi >= 0);
	// To pixels, rounded outward. |v/z| can be large when the box is off to the side: clamp.
	auto clampq = [](int32_t v) { return v<-(4 << 16) ? -(4 << 16) : v>(4 << 16) ? (4 << 16) : v; };
	const int64_t fx = focal_x();
	int x0 = static_cast<int>(((fx << 16) + fx * clampq(ax)) >> 16) - 1;
	int x1 = static_cast<int>(((fx << 16) + fx * clampq(bx)) >> 16) + 2;
	int y0 = static_cast<int>(((static_cast<int64_t>(cy) << 16) + fy * static_cast<int64_t>(clampq(ay))) >> 16) - 1;
	int y1 = static_cast<int>(((static_cast<int64_t>(cy) << 16) + fy * static_cast<int64_t>(clampq(by))) >> 16) + 2;
	if (x0 < 0)
		x0 = 0;
	if (x1 > width)
		x1 = width;
	if (y0 < 0)
		y0 = 0;
	if (y1 > vh)
		y1 = vh;
	return first_open_row(y0, y1, x0, x1) == y1;
}

// A leaf with this many faces or fewer is not tested against the view: testing it costs more.
constexpr int few_marks = 3;
void walk(int n, int planes_left) {
	if (lines_left <= 0)
		return;
	if (n < 0) {
		int l = ~n;
		if (leaf_frame[l] != vis_frame)
			return;
		const map::leaf & lf = leaves[l];
		if (planes_left && lf.nummarks > few_marks && box_culled(lf.mins, planes_left) < 0)
			return;
		for (int i = 0; i < lf.nummarks; i++)
			face_frame[marks[lf.firstmark + i]] = frame;
		if (leaf_watch[l >> 3] & (1 << (l & 7)))
			leaf_reached(l);
		return;
	}
	if (node_frame[n] != vis_frame)
		return;
	const map::node & nd = nodes[n];
	if (planes_left && (planes_left = box_culled(nd.mins, planes_left)) < 0)
		return;
	if (occ_on && (occ_worth[n >> 3] & (1 << (n & 7))) && box_occluded(nd.mins, nd.maxs)) {
		stats.nodes_occluded++;
		return;
	}
	stats.nodes_walked++;
	const int side = side_of(planes[nd.plane], cam);
	walk(nd.children[side], planes_left);
	for (int i = 0; i < nd.numfaces; i++) {
		int fi = nd.firstface + i;
		if (face_frame[fi] != frame)
			continue;
		if (faces[fi].side != side)
			continue; // facing away
		TICK(prof_walk);
		draw_face(fi);
		if (lines_left <= 0)
			return;
	}
	walk(nd.children[side ^ 1], planes_left);
}

// Paint what nothing covered in rows y0 to y1, in colour index: with fog, what is past the far
// plane, in the fog's colour; else black; with ground, first 0 ("undrawn", for the ground's
// pass), then the sky above the ground. Two pixels a word where it can.
typedef uint32_t __attribute__((may_alias)) word_alias;
COLD void fill_gaps(int y0, int y1, int index) {
#ifdef RENDER_WIDE // a byte a pixel
	for (int y = y0; y < y1; y++) {
		const scanline & L = lines[y];
		if (L.n != line_full)
			for (int i = 0; i < L.n; i++)
				memset(fb + y * width + L.s[i], index, L.e[i] - L.s[i]);
	}
#else
	const uint16_t c = static_cast<uint16_t>(index | index << 8);
	static uint32_t cc; // in memory, for the DMA to read
	cc = c | static_cast<uint32_t>(c) << 16;
	for (int y = y0; y < y1; y++) {
		scanline & L = lines[y];
		if (L.n == line_full)
			continue;
		for (int i = 0; i < L.n; i++) {
			uint16_t * p = fb + y * width + L.s[i];
			uint16_t * e = fb + y * width + L.e[i];
			if (p < e && (reinterpret_cast<uintptr_t>(p) & 2))
				*p++ = c;
			int words = static_cast<int>(e - p) >> 1;
#if defined(__arm__)
			if (words) { // DMA 3, 32 bits a unit from a fixed source: the CPU waits till it is done
				volatile uint32_t * dma3 = reinterpret_cast<volatile uint32_t *>(0x040000D4);
				dma3[0] = reinterpret_cast<uint32_t>(&cc);
				dma3[1] = reinterpret_cast<uint32_t>(p);
				dma3[2] = 0x85000000u | static_cast<uint32_t>(words); // enable, 32 bit, source fixed
				p += 2 * words;
			}
#else
			for (; words; words--, p += 2)
				*reinterpret_cast<word_alias *>(p) = cc;
#endif
			if (p < e)
				*p = c;
		}
	}
#endif
}

// The faces in node n's subtree, counting a face once for each leaf that marks it: what an
// occlusion test there could save. Marks occ_worth.
COLD int count_faces(int n) {
	if (n < 0)
		return leaves[~n].nummarks;
	const map::node & nd = nodes[n];
	int count = nd.numfaces + count_faces(nd.children[0]) + count_faces(nd.children[1]);
	if (count >= OCC_MIN_FACES)
		occ_worth[n >> 3] |= 1 << (n & 7);
	return count;
}

template <class T> const T * section(const uint8_t * blob, int s) {
	return reinterpret_cast<const T *>(blob + hdr->sec[s].offset);
}

} // namespace

COLD bool init(const uint8_t * blob, uint8_t * tex_ram, uint32_t tex_ram_size) {
	hdr = reinterpret_cast<const map::header *>(blob);
	if (hdr->magic != map::blob_magic || hdr->version != map::blob_version)
		return false;
	planes = section<map::plane>(blob, map::sec_planes);
	nodes = section<map::node>(blob, map::sec_nodes);
	leaves = section<map::leaf>(blob, map::sec_leaves);
	marks = section<uint16_t>(blob, map::sec_marks);
	faces = section<map::face>(blob, map::sec_faces);
	faceverts = section<uint16_t>(blob, map::sec_faceverts);
	verts = section<int32_t>(blob, map::sec_verts);
	textures = section<map::texture>(blob, map::sec_textures);
	texdata = section<uint8_t>(blob, map::sec_texdata);
	vis = section<uint8_t>(blob, map::sec_vis);
	pal = section<uint16_t>(blob, map::sec_palette);
	cams = section<map::camera>(blob, map::sec_cameras);
	num_nodes = hdr->sec[map::sec_nodes].count;
	num_leaves = hdr->sec[map::sec_leaves].count;
	num_faces = hdr->sec[map::sec_faces].count;
	num_verts = hdr->sec[map::sec_verts].count;
	num_cams = hdr->sec[map::sec_cameras].count;
	if (num_nodes > max_nodes || num_leaves > max_leaves || num_faces > max_faces || num_verts > 65535 ||
	    hdr->sec[map::sec_textures].count > max_textures)
		return false;
#ifdef RENDER_LIGHT
	lightmaps = nullptr;
	if (hdr->sec[map::sec_lights].count == static_cast<uint32_t>(num_faces) && num_faces) {
		lightmaps = section<map::light_map>(blob, map::sec_lights);
		light_bytes = reinterpret_cast<const uint8_t *>(lightmaps + num_faces);
	}
#endif
	for (uint32_t i = 0; i < hdr->sec[map::sec_textures].count; i++)
		if (textures[i].w != 64 || textures[i].h != 64)
			return false;
	if (tex_ram && hdr->sec[map::sec_texdata].count <= tex_ram_size) {
		memcpy(tex_ram, texdata, hdr->sec[map::sec_texdata].count);
		texdata = tex_ram;
	}
#ifndef RENDER_DEPTH
	find_flat_texels(static_cast<int>(hdr->sec[map::sec_textures].count));
	find_gone_depths();
#endif
	vis_leaf = -1;
	vis_frame = 255; // the first marking clears the last map's
	memset(occ_worth, 0, sizeof(occ_worth));
	count_faces(0);
	memcpy(colormap, section<uint8_t>(blob, map::sec_colormap), sizeof(colormap));
	far_z = fog_start_z = INT32_MAX;
	fog_index = 0;
	if (hdr->sec[map::sec_fog].count) {
		const map::fog & fg = *section<map::fog>(blob, map::sec_fog);
		if (fg.bins > max_fog_bins || fg.levels != hdr->sec[map::sec_fogmaps].count)
			return false;
		fogmaps = section<uint8_t>(blob, map::sec_fogmaps);
		far_z = fg.end;
		fog_start_z = fg.start;
		fog_g = fg.g;
		fog_c = fg.c;
		fog_k = fg.k;
		fog_bins = fg.bins;
		fog_bin_bits = fg.bin_bits;
		fog_index = fg.index;
		fog_levels = fg.levels;
		memcpy(fog_bin_level, fg.level, fg.bins + 1);
	}
	if (!ground::init(hdr, blob))
		return false;
	memcpy(recip_tab, recip_rom, sizeof(recip_tab));
	for (int i = 1; i < seg_len; i++)
		inv_len[i] = (65536 + i / 2) / i;
	frame = 0;
	set_view(max_rows, 120);
	return true;
}

#ifdef RENDER_WIDE
COLD void set_view(int rows, int focal, int columns) {
	width = columns * rows <= max_cells && (columns == 120 || columns == 240) ? columns : 120;
#else
COLD void set_view(int rows, int focal) {
#endif
	vh = rows;
	fy = focal;
	cy = rows / 2;
	cb = rows - cy;
	ky = 240 / focal;
	ground::set_view(rows, focal);
}

COLD int view_rows() { return vh; }
COLD int point_leaf(const int32_t pos[3]) { return leaf_at(pos); }
COLD void watch_leaf(int l, bool on) {
	if (l > 0 && l < max_leaves) {
		if (on)
			leaf_watch[l >> 3] |= static_cast<uint8_t>(1 << (l & 7));
		else
			leaf_watch[l >> 3] &= static_cast<uint8_t>(~(1 << (l & 7)));
	}
}
COLD int open_runs(int y, const uint8_t *& s, const uint8_t *& e) {
	s = lines[y].s;
	e = lines[y].e;
	return lines[y].n == line_full ? 0 : lines[y].n;
}
COLD const uint16_t * palette() { return pal; }
COLD int num_cameras() { return num_cams; }
#ifdef RENDER_DEPTH
void keep_depth(bool on) { depth_wanted = on; }
#endif
#ifdef RENDER_LIGHT
void set_lighting(bool on) { light_on = on; }
bool has_lightmaps() { return lightmaps != nullptr; }
#endif

COLD void to_view(const int32_t p[3], int32_t v[3]) {
	int32_t q[3] = { p[0] >> 12, p[1] >> 12, p[2] >> 12 }; // as transform(): Q4 against Q14
	v[0] = ((q[0] * cR[0] + q[1] * cR[1] + q[2] * cR[2]) >> 2) - cam_view[0];
	v[1] = ((q[0] * cD[0] + q[1] * cD[1] + q[2] * cD[2]) >> 2) - cam_view[1];
	v[2] = ((q[0] * cF[0] + q[1] * cF[1] + q[2] * cF[2]) >> 2) - cam_view[2];
}
COLD int centre_row() { return cy; }
COLD int focal_rows() { return fy; }
COLD int fog_of(int32_t z) { return z >= fog_start_z && fog_levels ? fog_level_z(z) * 256 / fog_levels : 0; }
COLD uint16_t fog_colour() { return pal[fog_index]; }
COLD int32_t far_plane() { return far_z; }

COLD camera get_camera(int i) {
	const map::camera & c = cams[i];
	return camera { { c.pos[0], c.pos[1], c.pos[2] }, c.yaw, c.pitch };
}

COLD void render(const camera & c, pixel * target) {
	fb = target;
	stats = frame_stats {};
	if (++frame == 0) { // stamps wrapped: forget every old one
		memset(face_frame, 0, num_faces);
		for (view_vert & v : vcache)
			v.frame = 0;
		frame = 1;
	}
	prof_last = clock();
	ground::unwatch(); // the sprites' depths are this frame's (ground.h's watch)
	for (int i = 0; i < 3; i++)
		cam[i] = c.pos[i];
	int32_t sy = sinq(c.yaw), cyaw = cosq(c.yaw), sp = sinq(c.pitch), cp = cosq(c.pitch);
	cy = vh / 2;
#ifdef RENDER_DEPTH
	depth_on = ground::present() || depth_wanted;
	if (depth_on) // the sky keeps 0: nothing is farther
		memset(zbuf, 0, sizeof(uint16_t) * width * vh);
#else
	near_on = ground::present();
	if (near_on)
		memset(near_w, 0, sizeof near_w);
	near_face.f = nullptr;
	far_w = 255;
#endif
	if (ground::present()) { // the pitch as a shear: the horizon moves, the view stays level
		int shear = cp > 0 ? fy * sp / cp : vh;
		cy += shear < -vh ? -vh : shear > vh ? vh : shear;
		sp = 0;
		cp = 1 << 14;
#ifndef RENDER_DEPTH
		ground::look(cam, c.yaw, cy);
#endif
	}
	cb = vh - cy;
	cF[0] = -((sy * cp) >> 14);
	cF[1] = sp;
	cF[2] = -((cyaw * cp) >> 14);
	cR[0] = cyaw;
	cR[1] = 0;
	cR[2] = -sy;
	cD[0] = -((sy * sp) >> 14);
	cD[1] = -cp;
	cD[2] = -((cyaw * sp) >> 14);
	int32_t frustum[5][3]; // world-space inward normals of the side planes, then the far plane
	for (int i = 0; i < 3; i++) {
		frustum[0][i] = cF[i] + cR[i]; // left:   z + x >= 0
		frustum[1][i] = cF[i] - cR[i]; // right:  z - x >= 0
		frustum[2][i] = cy * cF[i] + fy * cD[i]; // top:    cy z + fy y >= 0
		frustum[3][i] = cb * cF[i] - fy * cD[i]; // bottom: cb z - fy y >= 0
		frustum[4][i] = -cF[i]; // far: far - z >= 0
		aR[i] = cR[i] < 0 ? -cR[i] : cR[i];
		aD[i] = cD[i] < 0 ? -cD[i] : cD[i];
		aF[i] = cF[i] < 0 ? -cF[i] : cF[i];
	}
	cam_view[0] = dot_q14(cam, cR, 14);
	cam_view[1] = dot_q14(cam, cD, 14);
	cam_view[2] = dot_q14(cam, cF, 14);
	set_box_planes(frustum);
	for (int y = 0; y < vh; y++) {
		lines[y].n = 1;
		lines[y].s[0] = 0;
		lines[y].e[0] = width;
	}
	lines_left = vh;
	occ_on = false;
	occ_tests = 0;
	mark_visible(leaf_at(cam));
	TICK(prof_mark);
	walk(0, far_z == INT32_MAX ? 15 : 31);
	occ_wait = occ_wait ? occ_wait - 1 : occ_tests >= occ_enough && !stats.nodes_occluded ? occ_rest : 0;
	TICK(prof_walk);
	fill_gaps(0, vh, ground::present() ? 0 : fog_index);
	TICK(prof_fill);
#ifdef RENDER_DEPTH
	const bool ground_left = lines_left || depth_on; // with depth, ground can hide the BSP anywhere
#else
	const bool ground_left = lines_left || far_w < 255; // else the BSP has drawn every pixel, and near
#endif
	if (ground_left && ground::present()) {
		uint32_t t0 = clock();
		int top = ground::draw(fb, cam, c.yaw, cy, lines_left != 0);
		fill_gaps(0, top, ground::sky_index());
		stats.ground_cycles = clock() - t0;
	}
	TICK(prof_ground);
}

} // namespace renderer

#ifdef SPAN_ARM
// What span_arm.s needs of the renderer's own: recip_tab, inv_len, &fb. In IWRAM (.data).
extern "C" const void * span_globals[3];
const void * span_globals[3] = { renderer::recip_tab, renderer::inv_len, &renderer::fb };
#endif
