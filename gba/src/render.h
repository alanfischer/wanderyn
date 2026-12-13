// A software BSP renderer for the GBA: a front-to-back BSP walk over the PVS (with frustum and
// occlusion culling), a per-scanline list of undrawn runs so no pixel is drawn twice, and
// textured spans: affine for faces whose depth hardly varies, otherwise exact every 16 pixels
// and linear between. Integer only, so the PC build draws the same pixels as the GBA.
#pragma once
#include <stdint.h>

namespace R {

constexpr int W = 120;   // logical pixels; each is written as a pair on the GBA's 240-wide mode 4
constexpr int H = 160;   // the most rows a view can have

struct Camera {
    int32_t pos[3];      // Q16 map units
    int yaw, pitch;      // 1024 to a turn; pitch up is positive
};

// Profile buckets: where a frame's cycles go, when profile is on.
enum {
    P_MARK,    // finding the camera's leaf, marking the PVS
    P_WALK,    // the BSP walk itself: node tests, frustum culls, face marking
    P_FACE,    // a face's vertices: transform, clip, project
    P_EDGE,    // walking its edges into per-row bounds
    P_COVER,   // finding the rows' undrawn runs
    P_SETUP,   // texture gradients, once per face that draws
    P_SPAN,    // filling pixels
    P_FILL,    // blacking out anything nothing covered
    P_COUNT
};

// Counters for the last frame. spans, segments and pixels (and the cycle buckets) are only
// counted when profile is on.
struct Stats {
    uint32_t leaves_visible, nodes_walked, nodes_occluded, faces_tried, faces_drawn,
        faces_affine, spans, segments, pixels;
    uint32_t cycles[P_COUNT];
};

extern Stats stats;
extern bool profile;                 // fill stats.cycles, timed with clock()
extern uint32_t (*clock)();          // a cycle counter, set by the platform

// blob: the converter's output. tex_ram: where to copy the textures (fast RAM on the GBA), or
// nullptr to read them in place.
bool init(const uint8_t* blob, uint8_t* tex_ram);
// The view: how many rows to draw (from the top of fb) and the vertical focal length in rows.
// 160 rows at 120 is the full screen with square pixels; 128 at 120 leaves a 32-row status bar;
// 80 at 60 is half the rows, for the display to show each one twice. Defaults to 160 at 120.
void set_view(int rows, int focal);
int view_rows();
// fb: W x H 16-bit cells, row after row. Each cell is one pixel's palette index, twice.
void render(const Camera& cam, uint16_t* fb);
// Which leaf the camera is in (0 is the solid outside).
int point_leaf(const int32_t pos[3]);

const uint16_t* palette();           // 256 BGR555 colours
int num_cameras();
Camera camera(int i);

}  // namespace R
