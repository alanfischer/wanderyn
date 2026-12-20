// See sprites.h. A sprite's cell covers span map units up and across: cell_h rows and cell_w
// pixels, each pixel twice as wide as a row is tall, as the renderer's are. On screen it is
// scaled as the renderer projects (60 / z across, fy / z down), with one depth and one fog for
// the whole sprite, at its feet.
#include "sprites.h"

#include <string.h>

#include "angle.h"
#include "map.h"
#include "render.h"

namespace sprites {
namespace {

constexpr uint32_t magic = 0x53505231; // "SPR1"

struct header {
	uint32_t magic, version;
	uint16_t sheets, dirs, columns, cell_w, cell_h, anims, pad[2];
	int32_t span; // Q16 map units
};
struct anim_info {
	uint8_t first, count;
	uint16_t ms;
};
struct sheet {
	char name[12];
	uint32_t frames; // offset of dirs x columns frame offsets
};

const uint8_t * blob_ = nullptr;
const header * h_ = nullptr;

const anim_info * anims_of() { return reinterpret_cast<const anim_info *>(h_ + 1); }
const sheet * sheets_of() { return reinterpret_cast<const sheet *>(anims_of() + h_->anims); }

} // namespace

bool init(const uint8_t * blob) {
	const header * h = reinterpret_cast<const header *>(blob);
	if (!blob || h->magic != magic || h->version != 1 || h->dirs != dirs || h->anims != anims) {
		blob_ = nullptr;
		h_ = nullptr;
		return false;
	}
	blob_ = blob;
	h_ = h;
	return true;
}

bool ready() { return h_ != nullptr; }

int sheet_of(const char * name) {
	for (int i = 0; h_ && i < h_->sheets; i++)
		if (strncmp(sheets_of()[i].name, name, sizeof sheets_of()[i].name) == 0)
			return i;
	return -1;
}

int column_of(anim a, uint32_t ms) {
	const anim_info & i = anims_of()[a];
	return i.first + static_cast<int>(ms / i.ms % i.count);
}

int dir_of(int yaw, const int32_t pos[3], const int32_t eye[3]) {
	const int to_eye = angle_of(static_cast<int64_t>(eye[0]) - pos[0], static_cast<int64_t>(eye[1]) - pos[1]);
	return ((to_eye - yaw + 64) & 1023) >> 7; // the nearest of 8, row k from k eighths round
}

void draw(uint16_t * fb, int s, int c, int d, const int32_t feet[3]) {
	if (!h_ || s < 0 || s >= h_->sheets)
		return;
	int32_t v[3];
	renderer::to_view(feet, v);
	const int32_t z = v[2];
	if (z < renderer::near_plane * 4 || z >= renderer::far_plane())
		return;
	const uint32_t * table = reinterpret_cast<const uint32_t *>(blob_ + sheets_of()[s].frames);
	const uint8_t * f = blob_ + table[d * h_->columns + c];
	const int x0 = f[0], w = f[1];
	if (!w)
		return;
	const uint16_t * col_off = reinterpret_cast<const uint16_t *>(f + 2);

	// Screen positions in Q16 pixels. Across, a cell is span * 60 / z; down, span * fy / z.
	const int rows = renderer::view_rows(), fy = renderer::focal_rows();
	const int64_t span = h_->span;
	const int64_t sx = (int64_t(60) << 16) + (int64_t(60) * v[0] << 16) / z; // the feet
	const int64_t sy = (int64_t(renderer::centre_row()) << 16) + (int64_t(fy) * v[1] << 16) / z;
	const int64_t cell_w = (60 * span << 16) / z, cell_h = (fy * span << 16) / z; // Q16 pixels
	if (cell_w < (1 << 16) || cell_h < (1 << 16))
		return; // too far to show
	const int64_t left = sx - cell_w / 2, top = sy - cell_h;
	// Source columns and rows a screen pixel steps, Q16.
	const int64_t du = (int64_t(h_->cell_w) << 32) / cell_w, dv = (int64_t(h_->cell_h) << 32) / cell_h;
	int xa = static_cast<int>((left + (int64_t(x0) << 32) / du + 0xFFFF) >> 16);
	int xb = static_cast<int>((left + (int64_t(x0 + w) << 32) / du + 0xFFFF) >> 16);
	if (xa < 0)
		xa = 0;
	if (xb > renderer::width)
		xb = renderer::width;
	const uint8_t * shade = renderer::shade(z, map::light_levels - 1);
#ifdef RENDER_DEPTH
	const int64_t dz = (int64_t(renderer::depth_k) << 16) / z;
	const uint16_t depth = static_cast<uint16_t>(dz > 65535 ? 65535 : dz);
#endif
	for (int x = xa; x < xb; x++) {
		const int u = static_cast<int>(((int64_t(x) << 16) + 0x8000 - left) * du >> 32) - x0;
		if (u < 0 || u >= w)
			continue;
		const uint8_t * run = f + col_off[u];
		for (; run[0] != 0xFF; run += 2 + run[1]) {
			const int r0 = run[0], n = run[1];
			// The screen rows whose centres fall in source rows [r0, r0 + n).
			int ya = static_cast<int>((top + (int64_t(r0) << 32) / dv - 0x8000 + 0xFFFF) >> 16);
			int yb = static_cast<int>((top + (int64_t(r0 + n) << 32) / dv - 0x8000 + 0xFFFF) >> 16);
			if (ya < 0)
				ya = 0;
			if (yb > rows)
				yb = rows;
			for (int y = ya; y < yb; y++) {
				int r = static_cast<int>(((int64_t(y) << 16) + 0x8000 - top) * dv >> 32) - r0;
				r = r < 0 ? 0 : r >= n ? n - 1 : r;
				const int i = y * renderer::width + x;
#ifdef RENDER_DEPTH
				if (renderer::zbuf[i] >= depth)
					continue;
				renderer::zbuf[i] = depth;
#endif
				fb[i] = static_cast<uint16_t>(shade[run[2 + r]] * 0x101);
			}
		}
	}
}

} // namespace sprites
