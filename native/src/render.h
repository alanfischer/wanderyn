// A software BSP renderer for the GBA: a front-to-back BSP walk over the PVS (with frustum and
// occlusion culling), a per-scanline list of undrawn runs so no pixel is drawn twice, and
// textured spans: affine for faces whose depth hardly varies, otherwise exact every 16 pixels
// and linear between. Integer only, so the PC build draws the same pixels as the GBA.
#pragma once
#include <stdint.h>

namespace renderer {

constexpr int width = 120; // logical pixels; each is written as a pair on the GBA's 240-wide mode 4
constexpr int max_rows = 160; // the most rows a view can have

struct camera {
	int32_t pos[3]; // Q16 map units
	int yaw, pitch; // 1024 to a turn; pitch up is positive. On a map with ground, pitch moves
	                // the horizon (a shear) rather than turning the view: see ground.cpp.
};

// Profile buckets: where a frame's cycles go, when profile is on.
enum profile_bucket {
	prof_mark, // finding the camera's leaf, marking the PVS
	prof_walk, // the BSP walk itself: node tests, frustum culls, face marking
	prof_face, // a face's vertices: transform, clip, project
	prof_edge, // walking its edges into per-row bounds
	prof_cover, // finding the rows' undrawn runs
	prof_setup, // texture gradients, once per face that draws
	prof_span, // filling pixels
	prof_fill, // blacking out anything nothing covered
	prof_ground, // the ground and sky, on a map with ground
	prof_count
};

// Counters for the last frame. spans, segments and pixels (and the cycle buckets) are only
// counted when profile is on, in a build with RENDER_PROFILE. Elsewhere the
// checks are compiled out: at run time they cost the hot paths about 5%.
struct frame_stats {
	uint32_t leaves_visible, nodes_walked, nodes_occluded;
	uint32_t faces_tried, faces_drawn, faces_affine;
	uint32_t spans, segments, pixels;
	uint32_t ground_cycles; // the ground and sky's pass, timed with clock() in every build
	uint32_t cycles[prof_count];
};

extern frame_stats stats;
#ifdef RENDER_PROFILE
constexpr bool profile_built = true;
#else
constexpr bool profile_built = false;
#endif
extern bool profile; // fill stats.cycles, timed with clock(): only if profile_built
extern uint32_t (*clock)(); // a cycle counter, set by the platform

// blob: the converter's output. tex_ram: where to copy the textures (fast RAM on the GBA), if
// they fit in tex_ram_size bytes; with nullptr, or if they don't, they are read in place.
bool init(const uint8_t * blob, uint8_t * tex_ram = nullptr, uint32_t tex_ram_size = 0);
// The view: how many rows to draw (from the top of fb) and the vertical focal length in rows.
// 160 rows at 120 is the full screen with square pixels; 128 at 120 leaves a 32-row status bar;
// 80 at 60 is half the rows, for the display to show each one twice. Defaults to 160 at 120.
void set_view(int rows, int focal);
int view_rows();
// fb: width x max_rows 16-bit cells, row after row. Each cell is one pixel's palette index, twice.
void render(const camera & cam, uint16_t * fb);
// Which leaf a point is in (0 is the solid outside).
int point_leaf(const int32_t pos[3]);
// For sprites drawn into the frame without a depth buffer (the GBA's): mark the leaves (point_leaf's)
// they stand in before render(). The walk goes front to back, and as it reaches each marked leaf
// it calls leaf_reached(l), if set; open_runs then gives what nothing nearer has drawn: row y's
// undrawn runs [s[i], e[i]), how many (0 once the row is drawn). A leaf the walk doesn't reach
// (out of view, or hidden whole) is never called for.
void watch_leaf(int l, bool on);
extern void (*leaf_reached)(int l);
int open_runs(int y, const uint8_t *& s, const uint8_t *& e);

#ifdef RENDER_DEPTH
// Depth testing between the BSP and the ground (the fx-CG50's build; the GBA has no room for it).
// On a map with ground, each pixel the BSP draws also gets its depth in zbuf, as depth_k / z
// (z in map units, so nearer is larger), and the ground draws over a BSP pixel it is nearer
// than: hills hide buildings behind them, and the ground hides faces below it. Without
// RENDER_DEPTH the BSP always wins, as on the GBA. With ground (or keep_depth), every pixel's
// depth is this frame's: 0 (farthest) where only sky is, so that sprites can be tested against it.
constexpr int32_t depth_k = 65535 * 4; // 65535 at the near plane, 4 units
extern uint16_t zbuf[width * max_rows];
// Depth on a map without ground too, for sprites drawn over it (the cathedral's props).
void keep_depth(bool on);
#endif

// The last render's view, for what is drawn over it (sprites.h): a point in view space (Q16
// map units: x right, y down, z forward), the centre row and the vertical focal length. And the
// map's fog: how much of it lies before view depth z (Q16), 0 to 256, its colour (BGR555), and
// where it ends (Q16 view z).
void to_view(const int32_t p[3], int32_t v[3]);
int centre_row();
int focal_rows();
int fog_of(int32_t z);
uint16_t fog_colour();
int32_t far_plane();
constexpr int32_t near_plane = 4 << 16; // Q16 view z

const uint16_t * palette(); // 256 BGR555 colours
int num_cameras();
camera get_camera(int i);

} // namespace renderer
