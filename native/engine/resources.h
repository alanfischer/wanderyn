// A resource pack: the assets that live beside a build rather than in it, so that adding more
// costs the build nothing. On the calculator it is Wanderyn.res in the storage memory, next to
// the add-in, whose own 2 MB holds the maps; each entry is read into RAM when it is wanted. It
// holds the sprites and the credits' pictures now (and on the GBA the music and the lines), and is meant for whatever else comes later. native/tools/resources.py writes it.
//
// Layout, in the build's byte order (big-endian for the calculator): a header, then count
// entries (a name of up to 15 characters, the kind of data, and where it is from the pack's
// start, 4-byte aligned, and how long), then the entries' data.
#pragma once
#include <stdint.h>
#include <string.h>

namespace resources {

constexpr uint32_t magic = 0x57525331; // "WRS1"
constexpr uint32_t version = 1;
constexpr uint32_t kind_sprites = 0x53505232; // sprites.h's sheets ("SPR2")
constexpr uint32_t kind_image = 0x31474D49; // a picture, such as a credits screen ("IMG1")
constexpr uint32_t kind_sound = 0x31444E53; // a recording: music or a line ("SND1")

// A picture's start (native/tools/image.py writes it): its size, its 16 colours (RGB565), then
// width * height / 2 bytes of pixels, row by row, the left of each two in the high half.
struct image {
	uint32_t magic;
	uint16_t w, h;
	uint16_t colours[16];
	const uint8_t * pixels() const { return reinterpret_cast<const uint8_t *>(this + 1); }
};
static_assert(sizeof(image) == 40, "");

// A recording's start (gba/tools/sound.py writes it): its rate, a second, and its length, then
// that many samples, signed 8-bit, one channel, and after them some silence (at least 1024
// samples), so that a machine reading a little past the end hears nothing.
struct sound {
	uint32_t magic, rate, length;
	const int8_t * samples() const { return reinterpret_cast<const int8_t *>(this + 1); }
};
static_assert(sizeof(sound) == 12, "");

struct header {
	uint32_t magic, version, count;
};
struct entry {
	char name[16];
	uint32_t kind, offset, size;
};
static_assert(sizeof(header) == 12 && sizeof(entry) == 28, "");

// The entries of a pack whose header and entries are at index, count of them; null if it
// isn't a pack.
inline const entry * entries(const uint8_t * index, int & count) {
	const header * h = reinterpret_cast<const header *>(index);
	count = 0;
	if (!index || h->magic != magic || h->version != version)
		return nullptr;
	count = static_cast<int>(h->count);
	return reinterpret_cast<const entry *>(h + 1);
}

// The size of a pack's header and entries, from its header.
inline uint32_t index_size(const header & h) { return sizeof(header) + h.count * sizeof(entry); }

} // namespace resources
