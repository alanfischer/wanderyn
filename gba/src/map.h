// The map blob written by gba/tools/convert.py, read in place from ROM. Keep in step with it.
#pragma once
#include <stdint.h>

namespace map {

enum {
    SEC_PLANES, SEC_NODES, SEC_LEAVES, SEC_MARKS, SEC_FACES, SEC_FACEVERTS, SEC_VERTS,
    SEC_TEXTURES, SEC_TEXDATA, SEC_VIS, SEC_PALETTE, SEC_COLORMAP, SEC_CAMERAS, SEC_COUNT
};

constexpr uint32_t MAGIC = 0x31424157;  // 'WAB1'
constexpr uint32_t VERSION = 1;
constexpr int LIGHT_LEVELS = 32;

struct Section { uint32_t offset, count; };
struct Header { uint32_t magic, version; Section sec[SEC_COUNT]; };

struct Plane { int32_t n[3]; int32_t dist; };          // normal Q30, dist Q16 map units

struct Node {                                           // children: >= 0 node, < 0 leaf ~c
    uint16_t plane;
    int16_t children[2];
    int16_t mins[3], maxs[3];
    uint16_t firstface, numfaces, parent;               // parent 0xFFFF at the root
};

struct Leaf {
    int16_t contents, parent;
    int16_t mins[3], maxs[3];
    uint16_t firstmark, nummarks;
    int32_t visofs;                                     // byte offset of its PVS row, -1 none
};

struct Face {
    uint16_t plane;
    uint8_t side, light;                                // side 1: faces against the plane
    uint16_t firstvert, numverts, tex, flags;
    int32_t s[3], soff;                                 // u = s.p + soff: s Q24, soff Q16 texels
    int32_t t[3], toff;
};

struct Texture { uint16_t w, h; uint8_t wshift, hshift; uint16_t pad; uint32_t offset; };

struct Camera { int32_t pos[3]; int16_t yaw, pitch; };  // pos Q16, angles 1024 to a turn

static_assert(sizeof(Plane) == 16, "");
static_assert(sizeof(Node) == 24, "");
static_assert(sizeof(Leaf) == 24, "");
static_assert(sizeof(Face) == 44, "");
static_assert(sizeof(Texture) == 12, "");
static_assert(sizeof(Camera) == 16, "");

}  // namespace map
