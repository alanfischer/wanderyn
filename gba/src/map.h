// The map blob written by gba/tools/convert.py, read in place from ROM. Keep in step with it.
#pragma once
#include <stdint.h>

namespace map {

enum section_id {
	sec_planes,
	sec_nodes,
	sec_leaves,
	sec_marks,
	sec_faces,
	sec_faceverts,
	sec_verts,
	sec_textures,
	sec_texdata,
	sec_vis,
	sec_palette,
	sec_colormap,
	sec_cameras,
	sec_count
};

constexpr uint32_t blob_magic = 0x31424157; // 'WAB1'
constexpr uint32_t blob_version = 1;
constexpr int light_levels = 32;

struct section {
	uint32_t offset, count;
};
struct header {
	uint32_t magic, version;
	section sec[sec_count];
};

struct plane {
	int32_t n[3]; // Q30
	int32_t dist; // Q16 map units
};

struct node { // children: >= 0 node, < 0 leaf ~c
	uint16_t plane;
	int16_t children[2];
	int16_t mins[3], maxs[3];
	uint16_t firstface, numfaces, parent; // parent 0xFFFF at the root
};

struct leaf {
	int16_t contents, parent;
	int16_t mins[3], maxs[3];
	uint16_t firstmark, nummarks;
	int32_t visofs; // byte offset of its PVS row, -1 none
};

struct face {
	uint16_t plane;
	uint8_t side, light; // side 1: faces against the plane
	uint16_t firstvert, numverts, tex, flags; // flags: face_sky
	int32_t s[3], soff; // u = s.p + soff: s Q24, soff Q16 texels
	int32_t t[3], toff;
};

constexpr uint16_t face_sky = 1; // the sky: a flat colour, full bright

struct texture {
	uint16_t w, h;
	uint8_t wshift, hshift;
	uint16_t pad;
	uint32_t offset;
};

struct camera {
	int32_t pos[3]; // Q16 map units
	int16_t yaw, pitch; // 1024 to a turn
};

static_assert(sizeof(plane) == 16, "");
static_assert(sizeof(node) == 24, "");
static_assert(sizeof(leaf) == 24, "");
static_assert(sizeof(face) == 44, "");
static_assert(sizeof(texture) == 12, "");
static_assert(sizeof(camera) == 16, "");

} // namespace map
