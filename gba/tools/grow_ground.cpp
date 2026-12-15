// The floor each hull walks on, baked into the ground section (map::ground_hull).
//
//   grow_ground GROUND.bin HULLS.bin
//
// GROUND.bin is a ground section as tools/ground.py packs it, up to the end of its floor;
// HULLS.bin gets what follows: a map::ground_hull for each hull, then their heights. ground.py
// appends it.
//
// The grids are grown by hop-godot's hop_heightfield_hull.h, the code src/ground_trace.h then
// traces them with, here in double. The floor's points are the cells' centres and its heights
// whole steps, so a grid's heights are whole steps of floor_step / q (q the grid's points to a
// cell): they are stored exact, and the GBA's grid is the grown surface exactly, never below it.
#include <cmath>
#include <cstddef>
#include <cstdio>
#include <cstring>
#include <vector>

#include <hop_heightfield_hull.h>

#include "map.h"

static_assert(sizeof(map::ground_hull) == 44, "the record ground.py's blob holds");

namespace {

// hopbsp::HULL_SIZES' half widths, by hull: the point, a player, a large monster.
const int hull_half[map::ground_hull_count] = { 0, 16, 32 };

std::vector<unsigned char> read_file(const char * path) {
	std::vector<unsigned char> b;
	FILE * f = fopen(path, "rb");
	if (!f)
		return b;
	int ch;
	while ((ch = fgetc(f)) != EOF)
		b.push_back(static_cast<unsigned char>(ch));
	fclose(f);
	return b;
}

int fail(const char * what) {
	fprintf(stderr, "grow_ground: %s\n", what);
	return 1;
}

} // namespace

int main(int argc, char ** argv) {
	if (argc != 3)
		return fail("usage: grow_ground GROUND.bin HULLS.bin");
	const std::vector<unsigned char> in = read_file(argv[1]);
	if (in.size() < sizeof(map::ground))
		return fail("no ground section");
	map::ground g;
	memcpy(&g, in.data(), offsetof(map::ground, cells));
	const size_t n = static_cast<size_t>(g.size) * g.size;
	const size_t floor_at = offsetof(map::ground, cells) + n * 2;
	if (in.size() != floor_at + n)
		return fail("the section is not a ground's, header, cells and floor");
	const unsigned char * floor = in.data() + floor_at;

	// The floor in steps, its points at the cells' centres: in cells, from cell (0, 0)'s centre.
	std::vector<double> steps(n);
	for (size_t k = 0; k < n; ++k)
		steps[k] = floor[k];
	hopbsp::heightfield<double> f;
	f.heights.data = steps.data();
	f.heights.width = g.size;
	f.width = f.depth = g.size;
	f.cell[0] = f.cell[1] = 1.0;
	const double cell = g.cell / 65536.0;

	// The records, then each grid's heights, from a 4-byte boundary after the floor.
	const size_t pad = (4 - in.size() % 4) % 4;
	size_t at = in.size() + pad + sizeof(map::ground_hull) * map::ground_hull_count;
	map::ground_hull hulls[map::ground_hull_count];
	std::vector<uint16_t> data[map::ground_hull_count];
	for (int h = 0; h < map::ground_hull_count; ++h) {
		const hopbsp::field_fit<double> fit = hopbsp::fit_footprint<double>(hull_half[h] / cell, hull_half[h] / cell);
		hopbsp::grown_field<double> grown;
		hopbsp::grow(f, fit, grown);
		const int q = fit.q;
		if (g.cell % q != 0 || g.floor_step % q != 0)
			return fail("a cell or a step that does not divide by the grid's points to a cell");

		// Heights in steps of floor_step / q, exact.
		const int gw = grown.field.width, gd = grown.field.depth;
		std::vector<uint16_t> v(static_cast<size_t>(gw) * gd);
		int x0 = gw, y0 = gd, x1 = -1, y1 = -1, top = 0;
		for (int j = 0; j < gd; ++j)
			for (int i = 0; i < gw; ++i) {
				const double s = grown.heights[static_cast<size_t>(j) * gw + i] * q;
				const long r = std::lround(s);
				if (std::fabs(s - r) > 1e-6 || r < 0 || r > 65535)
					return fail("a grown height that is not a whole step");
				v[static_cast<size_t>(j) * gw + i] = static_cast<uint16_t>(r);
				if (r == 0)
					continue;
				if (i < x0) x0 = i;
				if (i > x1) x1 = i;
				if (j < y0) y0 = j;
				if (j > y1) y1 = j;
				if (r > top) top = static_cast<int>(r);
			}
		if (x1 < 0)
			x0 = y0 = 0, x1 = y1 = -1; // nothing above the deepest floor

		// Its point (0, 0): the floor's, cell (0, 0)'s centre, out by the margin grow left.
		const int mu = static_cast<int>(std::lround((f.origin[0] - grown.field.origin[0]) * q));
		map::ground_hull & r = hulls[h];
		memset(&r, 0, sizeof r);
		r.cell = g.cell / q;
		for (int k = 0; k < 2; ++k)
			r.origin[k] = g.corner[k] + g.cell / 2 - mu * r.cell;
		r.base = g.floor_base;
		r.step = g.floor_step / q;
		r.top = r.base + r.step * top;
		r.half = static_cast<int32_t>(std::lround(fit.ru * cell * 65536));
		r.width = static_cast<uint16_t>(gw);
		r.depth = static_cast<uint16_t>(gd);
		r.x0 = static_cast<uint16_t>(x0);
		r.y0 = static_cast<uint16_t>(y0);
		r.w = static_cast<uint16_t>(x1 - x0 + 1);
		r.d = static_cast<uint16_t>(y1 - y0 + 1);
		r.offset = static_cast<uint32_t>(at);
		for (int j = y0; j <= y1; ++j)
			for (int i = x0; i <= x1; ++i)
				data[h].push_back(v[static_cast<size_t>(j) * gw + i]);
		at += data[h].size() * 2;
		at += at % 4; // the next grid from a 4-byte boundary
		printf("hull %d: half %g units, %d points a cell, %dx%d points, %dx%d stored (%zu KB)\n", h,
		       fit.ru * cell, q, gw, gd, r.w, r.d, data[h].size() * 2 / 1024);
	}

	FILE * out = fopen(argv[2], "wb");
	if (!out)
		return fail("can't write the hulls");
	const unsigned char zero[4] = {};
	fwrite(zero, 1, pad, out);
	fwrite(hulls, sizeof hulls[0], map::ground_hull_count, out);
	for (int h = 0; h < map::ground_hull_count; ++h) {
		fwrite(data[h].data(), 2, data[h].size(), out);
		if (data[h].size() % 2)
			fwrite(zero, 1, 2, out);
	}
	fclose(out);
	return 0;
}
