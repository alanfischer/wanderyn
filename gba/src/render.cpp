// See render.h. On the GBA this whole file is ARM code in IWRAM (see gba.ld and the Makefile).
//
// Fixed-point conventions:
//   world positions        Q16 map units (int32)
//   plane normals          Q30
//   camera basis           Q14 (from the sine table)
//   view-space positions   Q16, x right, y down, z forward
//
// The view is 120 pixels wide with a 90 degree horizontal field of view (fx = 60), and h rows
// with a vertical focal length fy: 120 for square pixels at full height, 60 when each row is
// shown twice. ky = 240 / fy.
//
// Texturing. For a pixel (x, y), let r' = (4x - 238, ky (y + 1/2 - h/2), 240): the view ray
// through the pixel's centre, scaled by 240 so that it is integer. For the face's plane n.p = d
// in view space, with d > 0, a texture coordinate u = s.p + u0 at that pixel is
//
//     u = Pu / Q,   Pu = d (s.r') + u0 (n.r'),   Q = n.r'
//
// and Pu and Q are both linear in x and y, so each is a few adds per pixel step. Spans divide
// (with a reciprocal table) every SEG pixels and step u and v linearly in between. Faces whose
// depth hardly varies skip all that: see "affine faces" below.

#include "render.h"

#include <string.h>

#include "map.h"
#include "tables.h"

#if defined(__arm__)
#define EWRAM_BSS __attribute__((section(".ewram_bss")))
#define IWRAM_DATA __attribute__((section(".iwram_data")))
#define COLD __attribute__((section(".rom_text"), noinline))   // run once a frame or less: ROM
#else
#define EWRAM_BSS
#define IWRAM_DATA
#define COLD
#endif
#define NOINLINE __attribute__((noinline))

#ifndef SEG_SHIFT
#define SEG_SHIFT 4
#endif

namespace R {

Stats stats;
bool profile = false;
static uint32_t no_clock() { return 0; }
uint32_t (*clock)() = no_clock;
static uint32_t prof_last;
// Charge the time since the last tick to bucket b.
#define TICK(b) do { if (profile) { uint32_t now_ = clock(); stats.cycles[b] += now_ - prof_last; prof_last = now_; } } while (0)

namespace {

constexpr int MAX_VERTS = 4096;
constexpr int MAX_FACES = 4096;
constexpr int MAX_NODES = 2048;
constexpr int MAX_LEAVES = 2048;
constexpr int MAX_GAPS = 12;           // undrawn runs a scanline can hold
constexpr int MAX_POLY = 32;           // vertices of a face after clipping
constexpr int32_t NEAR = 4 << 16;      // near plane, map units
constexpr int SEG = 1 << SEG_SHIFT;    // pixels between exact texture coordinates

const map::Header* hdr;
const map::Plane* planes;
const map::Node* nodes;
const map::Leaf* leaves;
const uint16_t* marks;
const map::Face* faces;
const uint16_t* faceverts;
const int32_t* verts;
const map::Texture* textures;
const uint8_t* texdata;
const uint8_t* vis;
const uint16_t* pal;
const map::Camera* cams;
int num_nodes, num_leaves, num_faces, num_verts, num_cams;

// View.
int vh = H;                            // rows drawn
int fy = 120, cy = 80, ky = 2;         // vertical focal length, centre row, 240 / fy

uint8_t colormap[map::LIGHT_LEVELS * 256] IWRAM_DATA;
int32_t recip_tab[257] IWRAM_DATA;
int32_t inv_len[SEG] IWRAM_DATA;       // 65536 / n

// Per frame.
uint16_t frame;
uint16_t leaf_frame[MAX_LEAVES] EWRAM_BSS;
uint16_t node_frame[MAX_NODES] EWRAM_BSS;
uint16_t face_frame[MAX_FACES] EWRAM_BSS;

struct ViewVert {
    int32_t x, y, z;                   // view space, Q16
    int32_t sx, sy;                    // screen, Q16: valid when out == 0
    uint16_t frame;
    uint8_t out;                       // outside which clip planes
    uint8_t pad;
};
ViewVert vcache[MAX_VERTS] EWRAM_BSS;

int32_t cam[3];                        // Q16
int32_t cR[3], cD[3], cF[3];           // Q14 right, down, forward
int32_t frustum[4][3];                 // world-space inward normals of the side planes
int32_t aR[3], aD[3], aF[3];           // |basis|, to bound a box's extent in view space

// Coverage: per scanline, the sorted runs not yet drawn. n == FULL once the row is done.
constexpr uint8_t FULL = 0xFF;
struct Line { uint8_t n; uint8_t s[MAX_GAPS], e[MAX_GAPS]; };
Line lines[H] IWRAM_DATA;
int lines_left;
bool drew;                             // anything drawn yet this frame

int32_t edge_a[H] EWRAM_BSS, edge_b[H] EWRAM_BSS;
uint16_t* fb;

// ---------------------------------------------------------------------------------------------

// 1/x for 0 < x < 2^31, as r / 2^sh with r in [2^30, 2^31).
inline int32_t recip(uint32_t x, int* sh) {
    int n = 0;
    if (x < (1u << 15)) { x <<= 16; n += 16; }
    if (x < (1u << 23)) { x <<= 8; n += 8; }
    if (x < (1u << 27)) { x <<= 4; n += 4; }
    if (x < (1u << 29)) { x <<= 2; n += 2; }
    if (x < (1u << 30)) { x <<= 1; n += 1; }
    uint32_t i = (x >> 22) - 256;
    uint32_t f = (x >> 8) & 0x3FFF;
    int32_t a = recip_tab[i], b = recip_tab[i + 1];
    *sh = 61 - n;
    return a - (int32_t)(((uint64_t)(uint32_t)(a - b) * f) >> 14);
}

inline int64_t shift_right(int64_t v, int s) { return s >= 0 ? v >> s : v << -s; }

inline int bitlen64(uint64_t v) {
    int n = 0;
    if (v >> 32) { v >>= 32; n += 32; }
    if (v >> 16) { v >>= 16; n += 16; }
    if (v >> 8) { v >>= 8; n += 8; }
    if (v >> 4) { v >>= 4; n += 4; }
    if (v >> 2) { v >>= 2; n += 2; }
    if (v >> 1) { v >>= 1; n += 1; }
    return n + (int)v;
}

// a x + b y + c, wrapping (the total fits in int32 even when a term does not).
inline int32_t lin(int32_t a, int x, int32_t b, int y, int32_t c) {
    return (int32_t)((uint32_t)a * (uint32_t)x + (uint32_t)b * (uint32_t)y + (uint32_t)c);
}

inline int32_t sinq(int a) { return SIN_Q14[a & 1023]; }
inline int32_t cosq(int a) { return SIN_Q14[(a & 1023) + 256]; }

inline int32_t dot_q14(const int32_t* a, const int32_t* b, int shift) {
    return (int32_t)(((int64_t)a[0] * b[0] + (int64_t)a[1] * b[1] + (int64_t)a[2] * b[2]) >> shift);
}

// ---------------------------------------------------------------------------------------------
// Faces

struct Face {
    const map::Face* f;
    bool ready;
    bool affine;                       // texture coordinates linear in screen space
    // Affine: u(x, y) = au x + bu y + cu, Q16 texels; duv is au and av packed.
    int32_t au, bu, cu, av, bv, cv;
    uint32_t duv;
    // Gradients: value at (x, y) = A x + B y + C.
    int32_t qa, qb, qc;
    int32_t ua, ub, uc, va, vb, vc;
    int ushift, vshift;                // extra shift turning Pu * recip(Q) into Q16 texels
    const uint8_t* tex;
    const uint8_t* cmap;
    int bx0, by0, bx1, by1;            // screen bounds
    int n;                             // polygon vertices, in sv and pv
};

Face cur;

NOINLINE void setup_face(Face& F) {
    const map::Face& f = *F.f;
    const map::Plane& p = planes[f.plane];
    // World plane, oriented the way the face points.
    int32_t nw[3] = {p.n[0], p.n[1], p.n[2]};
    int32_t dw = p.dist;
    if (f.side) { nw[0] = -nw[0]; nw[1] = -nw[1]; nw[2] = -nw[2]; dw = -dw; }
    // d' = n.cam - d > 0 for a face we can see; n' = -n in view space, Q21.
    int32_t dp = dot_q14(nw, cam, 30) - dw;
    if (dp < 1) dp = 1;
    int32_t np[3] = {-dot_q14(nw, cR, 23), -dot_q14(nw, cD, 23), -dot_q14(nw, cF, 23)};
    const int ry0 = ky * (1 - vh) / 2;  // r'.y at row 0
    F.qa = 4 * np[0];
    F.qb = ky * np[1];
    F.qc = -238 * np[0] + ry0 * np[1] + 240 * np[2];
    F.tex = texdata + textures[f.tex].offset;
    F.cmap = colormap + f.light * 256;

    for (int axis = 0; axis < 2; axis++) {
        const int32_t* s = axis ? f.t : f.s;
        int32_t off = axis ? f.toff : f.soff;
        // s in view space (Q24), and u at the camera (Q16), wrapped to one 64-texel repeat.
        int32_t sv[3] = {dot_q14(s, cR, 14), dot_q14(s, cD, 14), dot_q14(s, cF, 14)};
        int32_t u0 = (int32_t)((uint32_t)(dot_q14(s, cam, 24) + off) & ((64u << 16) - 1));
        // Pu coefficients per axis of r', Q32.
        int64_t k[3];
        for (int i = 0; i < 3; i++)
            k[i] = ((int64_t)dp * sv[i] + (((int64_t)u0 * np[i]) << 3)) >> 8;
        int64_t A = 4 * k[0], B = ky * k[1], C = -238 * k[0] + ry0 * k[1] + 240 * k[2];
        // Scale into int32 with headroom over the face's screen bounds.
        uint64_t m = 0;
        for (int c = 0; c < 4; c++) {
            int64_t v = A * (c & 1 ? F.bx1 : F.bx0) + B * (c & 2 ? F.by1 : F.by0) + C;
            uint64_t av = (uint64_t)(v < 0 ? -v : v);
            if (av > m) m = av;
        }
        int su = bitlen64(m) - 29;
        int32_t a = (int32_t)shift_right(A, su), b = (int32_t)shift_right(B, su),
                c = (int32_t)shift_right(C, su);
        // U16 = Pu_int * 2^(su+5) / Q_int.
        if (axis) { F.va = a; F.vb = b; F.vc = c; F.vshift = su + 5; }
        else      { F.ua = a; F.ub = b; F.uc = c; F.ushift = su + 5; }
    }
    F.ready = true;
    stats.faces_drawn++;
}

inline int32_t tex_coord(int32_t p, int32_t r, int sh, int extra) {
    return (int32_t)shift_right((int64_t)p * r, sh - extra);
}

// Texture coordinates packed in one register: u in the high half and v in the low, each as
// 6.10 fixed point over a 64-texel repeat. One add steps both; a carry out of v nudges u by
// 1/1024 of a texel, which is invisible.
inline uint32_t pack_uv(int32_t u16, int32_t v16) {
    return ((uint32_t)(u16 >> 6) << 16) | ((uint32_t)(v16 >> 6) & 0xFFFF);
}
inline uint32_t pack_step(int32_t du16, int32_t dv16) {
    return ((uint32_t)(du16 >> 6) << 16) + (uint32_t)(dv16 >> 6);
}

#define TEXEL(uv) tex[(((uv) & 0xFC00) >> 4) | ((uv) >> 26)]
#define PIXEL(i) { uint32_t c = cm[TEXEL(uv)]; dst[i] = (uint16_t)(c | (c << 8)); uv += duv; }

// n (> 0) pixels from dst, unrolled: Duff's device into a 16-pixel body. The first pass
// through the body does the n % 16 odd pixels (or all 16).
#define PIXELS(n) do {                                                          \
        int iters_ = ((n) + 15) >> 4;                                           \
        int k_ = (n) & 15;                                                      \
        if (k_) dst += k_ - 16;                                                 \
        switch (k_) {                                                           \
            do {                                                                \
            case 0:       PIXEL(0)                                              \
            case 15:      PIXEL(1)                                              \
            case 14:      PIXEL(2)                                              \
            case 13:      PIXEL(3)                                              \
            case 12:      PIXEL(4)                                              \
            case 11:      PIXEL(5)                                              \
            case 10:      PIXEL(6)                                              \
            case 9:       PIXEL(7)                                              \
            case 8:       PIXEL(8)                                              \
            case 7:       PIXEL(9)                                              \
            case 6:       PIXEL(10)                                             \
            case 5:       PIXEL(11)                                             \
            case 4:       PIXEL(12)                                             \
            case 3:       PIXEL(13)                                             \
            case 2:       PIXEL(14)                                             \
            case 1:       PIXEL(15)                                             \
                          dst += 16;                                            \
            } while (--iters_ > 0);                                             \
        }                                                                       \
    } while (0)

// Two passes, so that each loop fits in the ARM's registers: first the exact texture
// coordinates at every segment boundary (one reciprocal each), then the pixels.
__attribute__((noinline)) void draw_span(Face& F, int y, int x0, int x1) {
    const int n = x1 - x0;
    const int nseg = (n + SEG - 1) >> SEG_SHIFT;
    int32_t us[W / SEG + 2], vs[W / SEG + 2];
    {
        int32_t q = lin(F.qa, x0, F.qb, y, F.qc);
        int32_t pu = lin(F.ua, x0, F.ub, y, F.uc);
        int32_t pv = lin(F.va, x0, F.vb, y, F.vc);
        const int32_t qa = (int32_t)((uint32_t)F.qa << SEG_SHIFT), ua = (int32_t)((uint32_t)F.ua << SEG_SHIFT),
                      va = (int32_t)((uint32_t)F.va << SEG_SHIFT);
        const int ush = F.ushift, vsh = F.vshift;
        const int rem = n - (nseg - 1) * SEG;
        for (int k = 0;; k++) {
            int sh;
            int32_t r = recip(q > 0 ? (uint32_t)q : 1u, &sh);
            us[k] = tex_coord(pu, r, sh, ush);
            vs[k] = tex_coord(pv, r, sh, vsh);
            if (k == nseg) break;
            if (k + 1 < nseg) { q = lin(qa, 1, 0, 0, q); pu = lin(ua, 1, 0, 0, pu); pv = lin(va, 1, 0, 0, pv); }
            else { q = lin(F.qa, rem, 0, 0, q); pu = lin(F.ua, rem, 0, 0, pu); pv = lin(F.va, rem, 0, 0, pv); }
        }
    }
    uint16_t* dst = fb + y * W + x0;
    const uint8_t* tex = F.tex;
    const uint8_t* cm = F.cmap;
    int left = n;
    for (int k = 0; k < nseg; k++) {
        uint32_t uv = pack_uv(us[k], vs[k]);
        uint32_t duv;
        int len;
        if (left >= SEG) {
            len = SEG;
            duv = pack_step((us[k + 1] - us[k]) >> SEG_SHIFT, (vs[k + 1] - vs[k]) >> SEG_SHIFT);
        } else {
            len = left;
            int32_t inv = inv_len[left];
            duv = pack_step((int32_t)(((int64_t)(us[k + 1] - us[k]) * inv) >> 16),
                            (int32_t)(((int64_t)(vs[k + 1] - vs[k]) * inv) >> 16));
        }
        left -= len;
        PIXELS(len);
    }
}

// --- affine faces ------------------------------------------------------------------------
//
// When a face's depth hardly varies across it, its texture coordinates are close to linear in
// screen space, and a span needs no division at all. The error of the linear fit grows with
// the face's depth ratio and its size on screen; faces whose estimate is at most AFFINE_ERR
// pixels are drawn this way. u and v are exact at three of the polygon's vertices.

struct CV { int32_t x, y, z; };
struct SV { int32_t x, y; };  // screen, Q16
SV sv[MAX_POLY];              // the face being drawn: screen positions
CV pv[MAX_POLY];              // and view-space positions

constexpr int AFFINE_ERR = 2;

// Fit a + b x + c y through three (x, y, value) points: x, y in Q16 pixels, values Q16.
// Returns false if the points are (nearly) collinear.
bool fit_plane(const SV* p, const int32_t* val, int32_t* A, int32_t* B, int32_t* C) {
    int32_t dx1 = (p[1].x - p[0].x) >> 12, dy1 = (p[1].y - p[0].y) >> 12;   // Q4
    int32_t dx2 = (p[2].x - p[0].x) >> 12, dy2 = (p[2].y - p[0].y) >> 12;
    int32_t det = dx1 * dy2 - dx2 * dy1;                                       // Q8
    if (det > -64 && det < 64) return false;                                    // under 1/4 px^2
    int64_t du1 = val[1] - val[0], du2 = val[2] - val[0];
    int64_t na = du1 * dy2 - du2 * dy1, nb = du2 * dx1 - du1 * dx2;            // Q20
    bool neg = det < 0;
    int sh;
    int32_t r = recip((uint32_t)(neg ? -det : det), &sh);
    // value per pixel, Q16: n * 2^4 / det
    auto solve = [&](int64_t num) -> int32_t {
        int64_t a = num < 0 ? -num : num;
        int m = 0;
        while ((a >> m) >= (1ll << 31)) m++;
        int64_t q = (int64_t)(int32_t)(num >> m) * r;
        int32_t res = (int32_t)(q >> (sh - 4 - m));
        return neg ? -res : res;
    };
    *A = solve(na);
    *B = solve(nb);
    // At pixel centres: value(x, y) = A x + B y + C with x, y integers.
    *C = val[0] - (int32_t)(((int64_t)*A * (p[0].x - 32768) + (int64_t)*B * (p[0].y - 32768)) >> 16);
    return true;
}

NOINLINE bool setup_affine(Face& F, int n) {
    const map::Face& f = *F.f;
    int idx[3] = {0, n / 3, (2 * n) / 3};
    SV p[3];
    int32_t uv[2][3];
    for (int axis = 0; axis < 2; axis++) {
        const int32_t* s = axis ? f.t : f.s;
        int32_t off = axis ? f.toff : f.soff;
        int32_t svv[3] = {dot_q14(s, cR, 14), dot_q14(s, cD, 14), dot_q14(s, cF, 14)};   // Q24
        int32_t u0 = (int32_t)((uint32_t)(dot_q14(s, cam, 24) + off) & ((64u << 16) - 1));
        for (int k = 0; k < 3; k++) {
            const CV& c = pv[idx[k]];
            int32_t q[3] = {c.x, c.y, c.z};
            uv[axis][k] = dot_q14(svv, q, 24) + u0;
        }
    }
    for (int k = 0; k < 3; k++) p[k] = sv[idx[k]];
    if (!fit_plane(p, uv[0], &F.au, &F.bu, &F.cu)) return false;
    if (!fit_plane(p, uv[1], &F.av, &F.bv, &F.cv)) return false;
    F.duv = pack_step(F.au, F.av);
    F.tex = texdata + textures[f.tex].offset;
    F.cmap = colormap + f.light * 256;
    F.ready = true;
    stats.faces_drawn++;
    stats.faces_affine++;
    return true;
}


__attribute__((noinline)) void draw_span_affine(const Face& F, int y, int x0, int x1) {
    uint32_t uv = pack_uv(lin(F.au, x0, F.bu, y, F.cu), lin(F.av, x0, F.bv, y, F.cv));
    const uint32_t duv = F.duv;
    const uint8_t* tex = F.tex;
    const uint8_t* cm = F.cmap;
    uint16_t* dst = fb + y * W + x0;
    PIXELS(x1 - x0);
}

// Draw [a, b) of row y where nothing nearer has drawn yet, and mark it drawn.
inline void cover(Face& F, int y, int a, int b) {
    Line& L = lines[y];
    int n = L.n;
    for (int i = 0; i < n; i++) {
        int gs = L.s[i], ge = L.e[i];
        if (ge <= a) continue;
        if (gs >= b) break;
        int s = a > gs ? a : gs, e = b < ge ? b : ge;
        TICK(P_COVER);
        if (!F.ready) {
            if (!F.affine || !setup_affine(F, F.n)) { F.affine = false; setup_face(F); }
            TICK(P_SETUP);
            drew = true;
        }
        if (F.affine) draw_span_affine(F, y, s, e);
        else draw_span(F, y, s, e);
        if (profile) {                          // counted only when profiling: this is hot
            stats.spans++;
            stats.pixels += e - s;
            if (!F.affine) stats.segments += (e - s + SEG - 1) >> SEG_SHIFT;
            TICK(P_SPAN);
        }
        if (a <= gs) {
            if (b >= ge) {                      // gap filled
                for (int j = i + 1; j < n; j++) { L.s[j - 1] = L.s[j]; L.e[j - 1] = L.e[j]; }
                n--;
                i--;
            } else {
                L.s[i] = (uint8_t)b;            // left part filled
            }
        } else if (b >= ge) {
            L.e[i] = (uint8_t)a;                // right part filled
        } else {                                // middle filled: split
            if (n < MAX_GAPS) {
                for (int j = n; j > i + 1; j--) { L.s[j] = L.s[j - 1]; L.e[j] = L.e[j - 1]; }
                L.s[i + 1] = (uint8_t)b;
                L.e[i + 1] = (uint8_t)ge;
                n++;
            }
            L.e[i] = (uint8_t)a;
            i++;
        }
    }
    if (n == 0) {
        n = FULL;
        lines_left--;
    }
    L.n = (uint8_t)n;
}

// --- clipping and projection -------------------------------------------------------------------

// Signed distance to clip plane k (inside >= 0). 0 near, 1 left, 2 right, 3 top, 4 bottom.
inline int64_t plane_dist(const CV& v, int k) {
    switch (k) {
        case 0: return (int64_t)v.z - NEAR;
        case 1: return (int64_t)v.z + v.x;
        case 2: return (int64_t)v.z - v.x;
        case 3: return (int64_t)cy * v.z + (int64_t)fy * v.y;
        default: return (int64_t)cy * v.z - (int64_t)fy * v.y;
    }
}

NOINLINE int clip_poly(const CV* in, int n, CV* out, int k) {
    int m = 0;
    for (int i = 0; i < n; i++) {
        const CV& a = in[i];
        const CV& b = in[i + 1 == n ? 0 : i + 1];
        int64_t da = plane_dist(a, k), db = plane_dist(b, k);
        if (da >= 0) out[m++] = a;
        if ((da >= 0) != (db >= 0)) {
            int64_t num = da, den = da - db;
            if (den < 0) { num = -num; den = -den; }
            while (den >= (1ll << 30)) { den >>= 1; num >>= 1; }
            int sh;
            int32_t r = recip((uint32_t)(den > 0 ? den : 1), &sh);
            int32_t t = (int32_t)((num * r) >> (sh - 16));   // Q16, 0..1
            CV c;
            c.x = a.x + (int32_t)(((int64_t)(b.x - a.x) * t) >> 16);
            c.y = a.y + (int32_t)(((int64_t)(b.y - a.y) * t) >> 16);
            c.z = a.z + (int32_t)(((int64_t)(b.z - a.z) * t) >> 16);
            if (m < MAX_POLY) out[m++] = c;
        }
    }
    return m;
}

inline void project(int32_t x, int32_t y, int32_t z, int32_t* sx, int32_t* sy) {
    int sh;
    int32_t r = recip((uint32_t)(z > 0 ? z : 1), &sh);
    int32_t xz = (int32_t)(((int64_t)x * r) >> (sh - 16));
    int32_t yz = (int32_t)(((int64_t)y * r) >> (sh - 16));
    *sx = (60 << 16) + 60 * xz;
    *sy = (cy << 16) + fy * yz;
}

void transform(int vi, ViewVert& out) {
    const int32_t* p = verts + vi * 3;
    int32_t d[3] = {p[0] - cam[0], p[1] - cam[1], p[2] - cam[2]};
    out.x = dot_q14(d, cR, 14);
    out.y = dot_q14(d, cD, 14);
    out.z = dot_q14(d, cF, 14);
    CV c = {out.x, out.y, out.z};
    uint8_t o = 0;
    for (int k = 0; k < 5; k++)
        if (plane_dist(c, k) < 0) o |= 1 << k;
    out.out = o;
    if (!o) project(out.x, out.y, out.z, &out.sx, &out.sy);
    out.frame = frame;
}

void edge(const SV& p0, const SV& p1) {
    if (p0.y == p1.y) return;
    int32_t* dst = p0.y < p1.y ? edge_a : edge_b;
    const SV& top = p0.y < p1.y ? p0 : p1;
    const SV& bot = p0.y < p1.y ? p1 : p0;
    int ys = (top.y + 32767) >> 16, ye = (bot.y + 32767) >> 16;
    if (ys < 0) ys = 0;
    if (ye > vh) ye = vh;
    if (ys >= ye) return;
    int sh;
    int32_t r = recip((uint32_t)(bot.y - top.y), &sh);
    int64_t slope = ((int64_t)(bot.x - top.x) * r) >> (sh - 16);   // Q16 px per row
    int64_t x = top.x + ((((int64_t)ys << 16) + 32768 - top.y) * slope >> 16);
    if (ye - ys == 1) { dst[ys] = (int32_t)x; return; }
    int32_t xi = (int32_t)x, s = (int32_t)slope;
    for (int y = ys; y < ye; y++) { dst[y] = xi; xi += s; }
}

// Scratch for draw_face, off the stack: IWRAM's stack is small, and the BSP walk recurses.
CV clipbuf[2][MAX_POLY] EWRAM_BSS;

__attribute__((noinline)) void draw_face(int fi) {  // not inlined: walk recurses
    stats.faces_tried++;
    const map::Face& f = faces[fi];
    int n = f.numverts;
    if (n > MAX_POLY) n = MAX_POLY;
    uint8_t all = 0xFF, any = 0;
    const uint16_t* fv = faceverts + f.firstvert;
    for (int k = 0; k < n; k++) {
        ViewVert& v = vcache[fv[k]];
        if (v.frame != frame) transform(fv[k], v);
        all &= v.out;
        any |= v.out;
    }
    if (all) { TICK(P_FACE); return; }  // wholly outside one plane
    if (!any) {
        for (int k = 0; k < n; k++) {
            const ViewVert& v = vcache[fv[k]];
            sv[k].x = v.sx;
            sv[k].y = v.sy;
            pv[k] = {v.x, v.y, v.z};
        }
    } else {
        CV (&buf)[2][MAX_POLY] = clipbuf;
        for (int k = 0; k < n; k++) {
            const ViewVert& v = vcache[fv[k]];
            buf[0][k] = {v.x, v.y, v.z};
        }
        int cur_buf = 0;
        for (int k = 0; k < 5 && n >= 3; k++) {
            if (!(any & (1 << k))) continue;
            n = clip_poly(buf[cur_buf], n, buf[cur_buf ^ 1], k);
            cur_buf ^= 1;
        }
        if (n < 3) { TICK(P_FACE); return; }
        for (int k = 0; k < n; k++) {
            const CV& c = buf[cur_buf][k];
            project(c.x, c.y, c.z, &sv[k].x, &sv[k].y);
            pv[k] = c;
        }
    }
    int32_t zmin = pv[0].z, zmax = pv[0].z;
    for (int k = 1; k < n; k++) {
        if (pv[k].z < zmin) zmin = pv[k].z;
        if (pv[k].z > zmax) zmax = pv[k].z;
    }
    int32_t ymin = sv[0].y, ymax = sv[0].y, xmin = sv[0].x, xmax = sv[0].x;
    for (int k = 1; k < n; k++) {
        if (sv[k].y < ymin) ymin = sv[k].y;
        if (sv[k].y > ymax) ymax = sv[k].y;
        if (sv[k].x < xmin) xmin = sv[k].x;
        if (sv[k].x > xmax) xmax = sv[k].x;
    }
    int ys = (ymin + 32767) >> 16, ye = (ymax + 32767) >> 16;
    if (ys < 0) ys = 0;
    if (ye > vh) ye = vh;
    TICK(P_FACE);
    if (ys >= ye) return;
    // Skip the edge walk if every row it touches is already full.
    int y = ys;
    while (y < ye && lines[y].n == FULL) y++;
    if (y == ye) { TICK(P_COVER); return; }
    for (int k = 0; k < n; k++) edge(sv[k], sv[k + 1 == n ? 0 : k + 1]);
    TICK(P_EDGE);

    Face& F = cur;
    F.f = &f;
    F.ready = false;
    F.bx0 = (xmin >> 16) - 1; F.bx1 = (xmax >> 16) + 1;
    F.by0 = ys; F.by1 = ye;
    F.n = n;
    // Affine error estimate, in pixels: about a quarter of the depth ratio's excess over 1,
    // times the face's size on screen.
    int32_t extent = (xmax - xmin) > (ymax - ymin) ? (xmax - xmin) : (ymax - ymin);   // Q16
    F.affine = (int64_t)(zmax - zmin) * (extent >> 8) <= (int64_t)zmin * (4 * AFFINE_ERR << 8);
    for (; y < ye; y++) {
        if (lines[y].n == FULL) continue;
        int32_t a = edge_a[y], b = edge_b[y];
        int32_t l = a < b ? a : b, r = a < b ? b : a;
        int xs = (l + 32767) >> 16, xe = (r + 32767) >> 16;
        if (xs < 0) xs = 0;
        if (xe > W) xe = W;
        if (xs < xe) cover(F, y, xs, xe);
    }
    TICK(P_COVER);
}

// --- the tree -------------------------------------------------------------------------------

COLD int leaf_at(const int32_t pos[3]) {
    int n = 0;
    while (n >= 0) {
        const map::Node& nd = nodes[n];
        const map::Plane& p = planes[nd.plane];
        int64_t d = (((int64_t)p.n[0] * pos[0] + (int64_t)p.n[1] * pos[1] +
                      (int64_t)p.n[2] * pos[2]) >> 30) - p.dist;
        n = nd.children[d >= 0 ? 0 : 1];
    }
    return ~n;
}

void mark_leaf(int l) {
    leaf_frame[l] = frame;
    int p = (uint16_t)leaves[l].parent;
    while (p != 0xFFFF && p < num_nodes && node_frame[p] != frame) {
        node_frame[p] = frame;
        p = nodes[p].parent;
    }
}

NOINLINE void mark_visible(int camleaf) {
    if (camleaf == 0 || leaves[camleaf].visofs < 0) {
        for (int l = 1; l < num_leaves; l++) mark_leaf(l);
        stats.leaves_visible = num_leaves - 1;
        return;
    }
    const uint8_t* row = vis + leaves[camleaf].visofs;
    int count = 0;
    for (int l = 1; l < num_leaves; l++) {
        if (row[(l - 1) >> 3] & (1 << ((l - 1) & 7))) { mark_leaf(l); count++; }
    }
    if (leaf_frame[camleaf] != frame) { mark_leaf(camleaf); count++; }
    stats.leaves_visible = count;
}

// Is the box wholly outside one of the frustum's side planes?
bool box_culled(const int16_t* mins, const int16_t* maxs) {
    for (int k = 0; k < 4; k++) {
        const int32_t* n = frustum[k];
        int64_t d = 0;
        for (int i = 0; i < 3; i++) {
            int32_t c = ((int32_t)(n[i] > 0 ? maxs[i] : mins[i]) << 16) - cam[i];
            d += (int64_t)n[i] * c;
        }
        if (d < 0) return true;
    }
    return false;
}

// Is everything inside the box hidden behind what is already drawn? The box is bounded in view
// space (its centre transformed, its half-size through |basis|), then on screen; it is hidden if
// no row in that rectangle has an undrawn run in its columns. Front to back, everything drawn
// so far is nearer than anything in the box, so a hidden box can be skipped whole.
bool box_occluded(const int16_t* mins, const int16_t* maxs) {
    int32_t c[3], e[3];
    for (int i = 0; i < 3; i++) {
        c[i] = (((int32_t)mins[i] + maxs[i]) << 15) - cam[i];        // Q16, from the camera
        e[i] = (((int32_t)maxs[i] - mins[i]) << 15) + (1 << 16);     // half size + 1 unit
    }
    int32_t cz = dot_q14(c, cF, 14), ez = dot_q14(e, aF, 14);
    int32_t z0 = cz - ez, z1 = cz + ez;
    if (z0 < NEAR) return false;                                      // reaches the camera
    int32_t cx = dot_q14(c, cR, 14), ex = dot_q14(e, aR, 14);
    int32_t cyv = dot_q14(c, cD, 14), ey = dot_q14(e, aD, 14);
    int s0, s1;
    int32_t r0 = recip((uint32_t)z0, &s0), r1 = recip((uint32_t)z1, &s1);
    auto over = [&](int32_t v, bool nearz) -> int32_t {              // v / z in Q16
        return nearz ? (int32_t)(((int64_t)v * r0) >> (s0 - 16)) : (int32_t)(((int64_t)v * r1) >> (s1 - 16));
    };
    int32_t xlo = cx - ex, xhi = cx + ex, ylo = cyv - ey, yhi = cyv + ey;
    int32_t ax = over(xlo, xlo < 0), bx = over(xhi, xhi >= 0);
    int32_t ay = over(ylo, ylo < 0), by = over(yhi, yhi >= 0);
    // To pixels, rounded outward. |v/z| can be large when the box is off to the side: clamp.
    auto clampq = [](int32_t v) { return v < -(4 << 16) ? -(4 << 16) : v > (4 << 16) ? (4 << 16) : v; };
    int x0 = (int)((((int64_t)60 << 16) + 60 * (int64_t)clampq(ax)) >> 16) - 1;
    int x1 = (int)((((int64_t)60 << 16) + 60 * (int64_t)clampq(bx)) >> 16) + 2;
    int y0 = (int)((((int64_t)cy << 16) + fy * (int64_t)clampq(ay)) >> 16) - 1;
    int y1 = (int)((((int64_t)cy << 16) + fy * (int64_t)clampq(by)) >> 16) + 2;
    if (x0 < 0) x0 = 0;
    if (x1 > W) x1 = W;
    if (y0 < 0) y0 = 0;
    if (y1 > vh) y1 = vh;
    for (int y = y0; y < y1; y++) {
        const Line& L = lines[y];
        if (L.n == FULL) continue;
        for (int i = 0; i < L.n; i++) {
            if (L.e[i] <= x0) continue;
            if (L.s[i] >= x1) break;
            return false;
        }
    }
    return true;
}

void walk(int n) {
    if (lines_left <= 0) return;
    if (n < 0) {
        int l = ~n;
        if (leaf_frame[l] != frame) return;
        const map::Leaf& lf = leaves[l];
        if (box_culled(lf.mins, lf.maxs)) return;
        for (int i = 0; i < lf.nummarks; i++) face_frame[marks[lf.firstmark + i]] = frame;
        return;
    }
    if (node_frame[n] != frame) return;
    const map::Node& nd = nodes[n];
    if (box_culled(nd.mins, nd.maxs)) return;
    if (drew && box_occluded(nd.mins, nd.maxs)) { stats.nodes_occluded++; return; }
    stats.nodes_walked++;
    const map::Plane& p = planes[nd.plane];
    int64_t d = (((int64_t)p.n[0] * cam[0] + (int64_t)p.n[1] * cam[1] +
                  (int64_t)p.n[2] * cam[2]) >> 30) - p.dist;
    int side = d >= 0 ? 0 : 1;
    walk(nd.children[side]);
    for (int i = 0; i < nd.numfaces; i++) {
        int fi = nd.firstface + i;
        if (face_frame[fi] != frame) continue;
        if (faces[fi].side != side) continue;   // facing away
        TICK(P_WALK);
        draw_face(fi);
        if (lines_left <= 0) return;
    }
    walk(nd.children[side ^ 1]);
}

COLD void fill_gaps() {
    for (int y = 0; y < vh; y++) {
        Line& L = lines[y];
        if (L.n == FULL) continue;
        for (int i = 0; i < L.n; i++)
            for (int x = L.s[i]; x < L.e[i]; x++) fb[y * W + x] = 0;
    }
}

template <class T>
const T* section(const uint8_t* blob, int s) {
    return reinterpret_cast<const T*>(blob + hdr->sec[s].offset);
}

}  // namespace

COLD bool init(const uint8_t* blob, uint8_t* tex_ram) {
    hdr = reinterpret_cast<const map::Header*>(blob);
    if (hdr->magic != map::MAGIC || hdr->version != map::VERSION) return false;
    planes = section<map::Plane>(blob, map::SEC_PLANES);
    nodes = section<map::Node>(blob, map::SEC_NODES);
    leaves = section<map::Leaf>(blob, map::SEC_LEAVES);
    marks = section<uint16_t>(blob, map::SEC_MARKS);
    faces = section<map::Face>(blob, map::SEC_FACES);
    faceverts = section<uint16_t>(blob, map::SEC_FACEVERTS);
    verts = section<int32_t>(blob, map::SEC_VERTS);
    textures = section<map::Texture>(blob, map::SEC_TEXTURES);
    texdata = section<uint8_t>(blob, map::SEC_TEXDATA);
    vis = section<uint8_t>(blob, map::SEC_VIS);
    pal = section<uint16_t>(blob, map::SEC_PALETTE);
    cams = section<map::Camera>(blob, map::SEC_CAMERAS);
    num_nodes = hdr->sec[map::SEC_NODES].count;
    num_leaves = hdr->sec[map::SEC_LEAVES].count;
    num_faces = hdr->sec[map::SEC_FACES].count;
    num_verts = hdr->sec[map::SEC_VERTS].count;
    num_cams = hdr->sec[map::SEC_CAMERAS].count;
    if (num_nodes > MAX_NODES || num_leaves > MAX_LEAVES || num_faces > MAX_FACES ||
        num_verts > MAX_VERTS)
        return false;
    for (uint32_t i = 0; i < hdr->sec[map::SEC_TEXTURES].count; i++)
        if (textures[i].w != 64 || textures[i].h != 64) return false;
    if (tex_ram) {
        memcpy(tex_ram, texdata, hdr->sec[map::SEC_TEXDATA].count);
        texdata = tex_ram;
    }
    memcpy(colormap, section<uint8_t>(blob, map::SEC_COLORMAP), sizeof(colormap));
    memcpy(recip_tab, RECIP, sizeof(recip_tab));
    for (int i = 1; i < SEG; i++) inv_len[i] = (65536 + i / 2) / i;
    frame = 0;
    set_view(H, 120);
    return true;
}

COLD void set_view(int rows, int focal) {
    vh = rows;
    fy = focal;
    cy = rows / 2;
    ky = 240 / focal;
}

int view_rows() { return vh; }
COLD int point_leaf(const int32_t pos[3]) { return leaf_at(pos); }
const uint16_t* palette() { return pal; }
int num_cameras() { return num_cams; }
COLD Camera camera(int i) {
    const map::Camera& c = cams[i];
    return Camera{{c.pos[0], c.pos[1], c.pos[2]}, c.yaw, c.pitch};
}

COLD void render(const Camera& c, uint16_t* target) {
    fb = target;
    stats = Stats{};
    if (++frame == 0) {                 // stamps wrapped: forget every old one
        memset(leaf_frame, 0, sizeof(leaf_frame));
        memset(node_frame, 0, sizeof(node_frame));
        memset(face_frame, 0, sizeof(face_frame));
        for (int i = 0; i < num_verts; i++) vcache[i].frame = 0;
        frame = 1;
    }
    prof_last = clock();
    for (int i = 0; i < 3; i++) cam[i] = c.pos[i];
    int32_t sy = sinq(c.yaw), cyaw = cosq(c.yaw), sp = sinq(c.pitch), cp = cosq(c.pitch);
    cF[0] = (cyaw * cp) >> 14; cF[1] = (sy * cp) >> 14; cF[2] = sp;
    cR[0] = sy; cR[1] = -cyaw; cR[2] = 0;
    cD[0] = (cyaw * sp) >> 14; cD[1] = (sy * sp) >> 14; cD[2] = -cp;
    for (int i = 0; i < 3; i++) {
        frustum[0][i] = cF[i] + cR[i];              // left:   z + x >= 0
        frustum[1][i] = cF[i] - cR[i];              // right:  z - x >= 0
        frustum[2][i] = cy * cF[i] + fy * cD[i];    // top:    cy z + fy y >= 0
        frustum[3][i] = cy * cF[i] - fy * cD[i];    // bottom: cy z - fy y >= 0
        aR[i] = cR[i] < 0 ? -cR[i] : cR[i];
        aD[i] = cD[i] < 0 ? -cD[i] : cD[i];
        aF[i] = cF[i] < 0 ? -cF[i] : cF[i];
    }
    for (int y = 0; y < vh; y++) {
        lines[y].n = 1;
        lines[y].s[0] = 0;
        lines[y].e[0] = W;
    }
    lines_left = vh;
    drew = false;
    mark_visible(leaf_at(cam));
    TICK(P_MARK);
    walk(0);
    TICK(P_WALK);
    fill_gaps();
    TICK(P_FILL);
}

}  // namespace R
