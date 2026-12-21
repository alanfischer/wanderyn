// See sprites.h. A sprite's cell is cell x cell square pixels covering span map units up and
// across, the thing's origin on its middle column, `below` rows above its bottom. It is projected as the renderer projects (60 / z columns across, fy / z rows down), and
// those columns and rows are mapped onto the screen as the frame was, so a sprite lands where the
// renderer would have drawn it but in the screen's finer pixels. Its depth and fog are its feet's;
// each screen pixel is tested against the depth of the renderer pixel under it.
#include "sprites.h"

#include <string.h>

#include "angle.h"
#include "render.h"

namespace sprites {
namespace {

constexpr uint32_t magic = 0x53505232; // "SPR2"

struct header {
	uint32_t magic, version;
	uint16_t sheets, dirs, columns, cell, anims;
	uint16_t below; // rows of the cell under the thing's origin
	uint16_t flags, pad;
	int32_t span; // Q16 map units
};
struct anim_info {
	uint8_t first, count;
	uint16_t ms;
};
struct sheet {
	char name[12];
	uint32_t frames; // offset of dirs x columns frame offsets
	uint16_t colours[16]; // RGB565; 0 is never drawn
};

// The blobs added, each a set of sheets. A sheet's number is its set's, times 16, and its own.
constexpr int max_sets = 16, per_set = 16;
const header * sets_[max_sets];
int num_sets = 0;

const anim_info * anims_of(const header * h) { return reinterpret_cast<const anim_info *>(h + 1); }
const sheet * sheets_of(const header * h) { return reinterpret_cast<const sheet *>(anims_of(h) + h->anims); }
// Sheet s's set, or null if there is no sheet s.
const header * set_of(int s) {
	if (s < 0 || s / per_set >= num_sets)
		return nullptr;
	const header * h = sets_[s / per_set];
	return s % per_set < h->sheets ? h : nullptr;
}

// a + b, each channel held at its brightest, on RGB565.
inline uint16_t add(uint16_t a, uint16_t b) {
	const uint32_t r = (a >> 11) + (b >> 11), g = ((a >> 5) & 63) + ((b >> 5) & 63), bl = (a & 31) + (b & 31);
	return static_cast<uint16_t>((r > 31 ? 31 : r) << 11 | (g > 63 ? 63 : g) << 5 | (bl > 31 ? 31 : bl));
}

// a + (b - a) t / 256, on RGB565.
uint16_t mix(uint16_t a, uint16_t b, int t) {
	const int r = (a >> 11) + (((b >> 11) - (a >> 11)) * t >> 8);
	const int g = ((a >> 5) & 63) + ((((b >> 5) & 63) - ((a >> 5) & 63)) * t >> 8);
	const int bl = (a & 31) + (((b & 31) - (a & 31)) * t >> 8);
	return static_cast<uint16_t>(r << 11 | g << 5 | bl);
}

} // namespace

bool add(const uint8_t * blob) {
	const header * h = reinterpret_cast<const header *>(blob);
	if (!blob || h->magic != magic || h->version != 3 || (h->dirs != dirs && h->dirs != 1) || h->anims != anims ||
	    h->sheets > per_set || num_sets == max_sets)
		return false;
	sets_[num_sets++] = h;
	return true;
}

void clear() { num_sets = 0; }

int sheet_of(const char * name) {
	for (int k = 0; k < num_sets; k++)
		for (int i = 0; i < sets_[k]->sheets; i++)
			if (strncmp(sheets_of(sets_[k])[i].name, name, sizeof sheet::name) == 0)
				return k * per_set + i;
	return -1;
}

int column_of(int s, anim a, uint32_t ms) {
	const header * h = set_of(s);
	if (!h)
		return 0;
	const anim_info & i = anims_of(h)[a];
	return i.first + static_cast<int>(ms / i.ms % i.count);
}

int dir_of(int yaw, const int32_t pos[3], const int32_t eye[3]) {
	const int to_eye = angle_of(static_cast<int64_t>(eye[0]) - pos[0], static_cast<int64_t>(eye[1]) - pos[1]);
	return ((to_eye - yaw + 64) & 1023) >> 7; // the nearest of 8, row k from k eighths round
}

bool info_of(int s, sheet_info & out) {
	const header * h = set_of(s);
	if (!h)
		return false;
	out = sheet_info { h->cell, h->below, h->flags, sheets_of(h)[s % per_set].colours };
	return true;
}

const uint8_t * frame_of(int s, int c, int d) {
	const header * h = set_of(s);
	if (!h || c < 0 || c >= h->columns)
		return nullptr;
	const uint8_t * const blob = reinterpret_cast<const uint8_t *>(h);
	const uint32_t * table = reinterpret_cast<const uint32_t *>(blob + sheets_of(h)[s % per_set].frames);
	return blob + table[(h->dirs == 1 ? 0 : d & 7) * h->columns + c];
}

bool place(const screen & to, int s, const int32_t feet[3], placed & out) {
	const header * h = set_of(s);
	if (!h)
		return false;
	int32_t v[3];
	renderer::to_view(feet, v);
	const int32_t z = v[2];
	if (z < renderer::near_plane * 4 || z >= renderer::far_plane())
		return false;
	// The feet and the cell's size, in Q16 screen pixels: the renderer's projection, then the
	// frame's scaling onto the screen. One division, 1/z (2^48 / z, under 2^28), the rest by it:
	// a 64-bit division is slow on these CPUs (1400 cycles on the GBA's).
	const int fy = renderer::focal_rows();
	const int64_t r = (int64_t(1) << 48) / z;
	auto over_z = [r](int64_t x) { return x * r >> 32; }; // Q16 x / z, for |x| under 2^35
	const int64_t fx = (int64_t(60) << 16) + 60 * over_z(v[0]); // renderer columns
	const int64_t fr = (int64_t(renderer::centre_row()) << 16) + fy * over_z(v[1]);
	const int64_t sx = (int64_t(to.x0) << 16) + fx * to.xscale, sy = (int64_t(to.y0) << 16) + fr * to.yscale2 / 2;
	const int64_t size = over_z(h->span); // the cell's size, in Q16 focal lengths
	const int64_t cw = 60 * size * to.xscale, ch = fy * size * to.yscale2 / 2;
	if (cw < (1 << 16) || ch < (1 << 16))
		return false; // too far to show
	const int64_t below = ch * ((h->below << 16) / h->cell) >> 16; // the rows under the origin
	out = placed { sx - cw / 2, sy + below - ch, cw, ch, z };
	return true;
}

void draw(const screen & to, int s, int c, int d, const int32_t feet[3]) {
	const header * h = set_of(s);
	placed at;
	if (!h || (h->flags & flag_obj) || !place(to, s, feet, at))
		return;
	const int32_t z = at.z;
	const sheet & sh = sheets_of(h)[s % per_set];
	const uint8_t * f = frame_of(s, c, d);
	const bool added = h->flags & flag_add;
	if (!f || !f[1])
		return;
	const int x0 = f[0], w = f[1];
	const uint16_t * col_off = reinterpret_cast<const uint16_t *>(f + 2);
	const int rows = renderer::view_rows();
	const int64_t left = at.left, top = at.top, cw = at.cw, ch = at.ch;
	const int cell = h->cell;
	const int64_t du = (int64_t(cell) << 32) / cw, dv = (int64_t(cell) << 32) / ch; // Q16 a pixel
	// The frame's own pixels: the sprite stays inside them.
	const int vx0 = to.x0, vx1 = to.x0 + renderer::width * to.xscale;
	const int vy0 = to.y0, vy1 = to.y0 + rows * to.yscale2 / 2;
	int xa = static_cast<int>((left + (int64_t(x0) << 32) / du + 0xFFFF) >> 16);
	int xb = static_cast<int>((left + (int64_t(x0 + w) << 32) / du + 0xFFFF) >> 16);
	xa = xa < vx0 ? vx0 : xa;
	xb = xb > vx1 ? vx1 : xb;

	// Its colours, through the fog.
	uint16_t colours[16];
	const int fog = renderer::fog_of(z);
	const uint16_t fc = renderer::fog_colour();
	const uint16_t fog565 = static_cast<uint16_t>((fc & 31) << 11 | ((fc >> 5) & 31) << 6 | ((fc >> 9) & 1) << 5 | (fc >> 10));
	for (int i = 0; i < 16; i++) // a fire's light fades in the fog, toward nothing
		colours[i] = !fog ? sh.colours[i] : added ? mix(sh.colours[i], 0, fog) : mix(sh.colours[i], fog565, fog);
#ifdef RENDER_DEPTH
	const int64_t dz = (int64_t(renderer::depth_k) << 16) / z;
	const uint16_t depth = static_cast<uint16_t>(dz > 65535 ? 65535 : dz);
	// The renderer row under each screen row of the frame, as blit() maps them.
	static uint8_t row_of[256];
	for (int y = vy0; y < vy1 && y - vy0 < 256; y++)
		row_of[y - vy0] = static_cast<uint8_t>((y - vy0) * 2 / to.yscale2);
#endif
	for (int x = xa; x < xb; x++) {
		const int u = static_cast<int>(((int64_t(x) << 16) + 0x8000 - left) * du >> 32) - x0;
		if (u < 0 || u >= w)
			continue;
#ifdef RENDER_DEPTH
		const uint16_t * zcol = renderer::zbuf + (x - vx0) / to.xscale;
#endif
		uint16_t * out = to.px + x;
		for (const uint8_t * run = f + col_off[u]; run[0] != 0xFF; run += 2 + (run[1] + 1) / 2) {
			const int r0 = run[0], n = run[1];
			// The screen rows whose centres fall in source rows [r0, r0 + n).
			int ya = static_cast<int>((top + (int64_t(r0) << 32) / dv - 0x8000 + 0xFFFF) >> 16);
			int yb = static_cast<int>((top + (int64_t(r0 + n) << 32) / dv - 0x8000 + 0xFFFF) >> 16);
			ya = ya < vy0 ? vy0 : ya;
			yb = yb > vy1 ? vy1 : yb;
			const uint8_t * px = run + 2;
			for (int y = ya; y < yb; y++) {
#ifdef RENDER_DEPTH
				if (zcol[row_of[y - vy0] * renderer::width] >= depth)
					continue;
#endif
				int r = static_cast<int>(((int64_t(y) << 16) + 0x8000 - top) * dv >> 32) - r0;
				r = r < 0 ? 0 : r >= n ? n - 1 : r;
				const int i = (r & 1) ? px[r >> 1] & 15 : px[r >> 1] >> 4;
				uint16_t & o = out[y * to.stride];
				o = added ? add(o, colours[i]) : colours[i];
			}
		}
	}
}

} // namespace sprites
