// The map blob written by native/tools/convert.py, read in place from ROM. Keep in step with it.
// Everything in it is in Godot's axes (x, y up, z: the BSP's -x, z, y), in map units.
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
	sec_fog, // count 1 with fog, else 0
	sec_fogmaps, // count: fog levels
	sec_ground, // count 1 with ground (the island's terrain), else 0
	sec_story, // count: story points
	sec_things, // count: the map's things (soldiers and props)
	sec_lights, // count: faces, each a light_map (with convert.py --lightmaps), else 0
	sec_count
};

constexpr uint32_t blob_magic = 0x31424157; // 'WAB1'
constexpr uint32_t blob_version = 8;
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

// A face's lightmap (sec_lights, one per face, then their bytes): w x h luxels, each its light
// level times 8, from offset bytes into the section after the entries. Luxel (0, 0) is at u0,
// v0 in the face's own texel coordinates (as soff and toff, u = s.p + soff), and a texel is su,
// sv luxels (all Q16). w 0: none, the face keeps its one level (face::light).
struct light_map {
	uint32_t offset;
	uint16_t w, h;
	int32_t u0, v0, su, sv;
};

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

// Fog: none at start, all at end (the far plane). The renderer measures it in 1/z, which is
// linear on screen: a fog value g / z - c, in map units, is bin * 2^bin_bits, bin 0 at end
// and bin `bins` at start; level[bin] is the fog level there, 0 (none) to levels (all fog).
// Fog level f >= 1 uses fogmaps block f - 1: light_levels rows of 256, as the colormap.
struct fog {
	int32_t start, end; // Q16 map units, ahead of the camera
	int32_t g, c, k; // k = g / 7680, for a face's fog value (render.cpp: setup_face)
	uint8_t index, levels, bins, bin_bits; // index: the fog's palette colour
	uint8_t level[1]; // bins + 1 of them
};

// The ground (tools/ground.py): a heightfield drawn by columns into what the BSP leaves undrawn.
// size x size cells, row after row, by z ascending: colour (a palette index, lit) in the low
// byte, height in the high. Cell (c, r) covers x from corner[0] - c cell to one cell less, and
// z from corner[1] + r cell to one cell more: so its (c, r) to (c + 1, r + 1) diagonal, along
// which hop splits a cell, is the one Godot's terrain mesh splits it along. The edge of the grid is water, wider than any ray to the far plane. Over water
// a cell's height is the water's surface (base: the lowest height); after the cells, size x size
// bytes of the floor, which has the seabed there, for walking and swimming (floor()).
struct ground {
	int32_t corner[2]; // Q16 map units: x and z. Its columns run along -x, its rows along +z
	int32_t cell; // Q16 map units a cell
	int32_t inv_cell; // cells a map unit, Q24
	int32_t base, step; // Q16 map units: the height of height 0, and of each step up
	int32_t floor_base, floor_step; // the same, for the floor
	uint16_t size;
	uint8_t shift; // size = 1 << shift
	uint8_t sky; // the sky's palette index
	uint16_t cells[1]; // size * size of them

	const uint8_t * floor() const { return reinterpret_cast<const uint8_t *>(cells + size * size); }
	// After the floor: what the walk traces, a grid for each hull (ground_hulls).
	const struct ground_hull * hulls() const;
};

// The floor as a hull walks on it (tools/grow_ground.cpp, with hop-godot's
// hop_heightfield_hull.h): at each point, the highest floor under the hull's footprint centred
// there, so a box's sweep is its centre's sweep over its hull's grid (src/ground_trace.h).
// Hull 0 is the point hull, the floor itself; 1 (and 3, the same footprint) is a player's,
// 2 a large monster's, as in hop_bsp_hull.h's HULL_SIZES. Points are q to a cell, with the
// floor's own points among them; heights are exact, in steps of floor_step / q.
//
// A grid's points cover the floor and the footprint past it; only a rectangle of them holds
// anything but the deepest floor, and only it is stored: height = base + step * v inside it,
// base outside.
inline constexpr int ground_hull_count = 3;
struct ground_hull {
	int32_t origin[2]; // Q16 map units: point (0, 0)'s x and z
	int32_t cell; // Q16 map units between points
	int32_t base, step; // Q16 map units
	int32_t top; // Q16 map units: the highest point
	int32_t half; // Q16 map units: the footprint's half width it was grown for
	uint16_t width, depth; // points
	uint16_t x0, y0, w, d; // the stored rectangle
	uint32_t offset; // of its w * d heights (uint16), from the ground's start
};

inline const ground_hull * ground::hulls() const {
	const uintptr_t end = reinterpret_cast<uintptr_t>(floor() + size * size);
	return reinterpret_cast<const ground_hull *>((end + 3) & ~uintptr_t(3));
}

// A blob's ground, or null if it has none.
inline const ground * ground_of(const uint8_t * blob) {
	const header * h = reinterpret_cast<const header *>(blob);
	return h->sec[sec_ground].count ? reinterpret_cast<const ground *>(blob + h->sec[sec_ground].offset) : nullptr;
}

// A story point: one of the map's wanderyn_story entities (story::point_of names it).
struct story_point {
	char name[12]; // its targetname, ended by a zero
	int16_t number, pad;
	int32_t pos[3]; // Q16 map units
};

// A blob's story points, count of them.
inline const story_point * story_points(const uint8_t * blob, int & count) {
	const header * h = reinterpret_cast<const header *>(blob);
	count = static_cast<int>(h->sec[sec_story].count);
	return reinterpret_cast<const story_point *>(blob + h->sec[sec_story].offset);
}

// A thing the map places: a soldier or a darkling (wanderyn_monster_*), a prop (wanderyn_item_* and
// wanderyn_weapon_*: torches, the book, the weapons, the lifeboat, the portal) or an effect
// (wanderyn_effect: a fire, or the portal's swirl).
struct thing {
	char kind[12]; // its classname's last word, capitalised, ended by a zero: "Soldier", "Torch", "Effect"
	char name[12]; // its targetname, ended by a zero: "Bob" ("" if it has none); a darkling's, who
	               // it goes for first ("Player", "Bob")
	int16_t body; // its skin (a darkling's -1: any); an effect's type (0 a wall torch's fire, which the torch carries,
	              // 1 a tall torch's, 2 a campfire, 3 the portal's swirl)
	int16_t yaw; // the way it faces, 1024 to a turn
	int32_t pos[3]; // Q16 map units: its origin
};

// A blob's things, count of them.
inline const thing * things(const uint8_t * blob, int & count) {
	const header * h = reinterpret_cast<const header *>(blob);
	count = static_cast<int>(h->sec[sec_things].count);
	return reinterpret_cast<const thing *>(blob + h->sec[sec_things].offset);
}

static_assert(sizeof(plane) == 16, "");
static_assert(sizeof(node) == 24, "");
static_assert(sizeof(leaf) == 24, "");
static_assert(sizeof(face) == 44, "");
static_assert(sizeof(texture) == 12, "");
static_assert(sizeof(camera) == 16, "");
static_assert(sizeof(story_point) == 28, "");
static_assert(sizeof(thing) == 40, "");
static_assert(sizeof(ground_hull) == 44, "");

} // namespace map
