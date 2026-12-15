// path_render MAP.bin PATH.txt OUT.raw ROWS FOCAL: the renderer on a PC, at each camera of PATH.txt
// (one "x y z yaw pitch" a line), in the view of ROWS rows at focal length FOCAL (as set_view).
// Writes each frame's 120 x ROWS palette indices, then the map's 256 BGR555 colours.
// tools/path_gif.py reads it.
#include <cstdio>
#include <cstdlib>
#include <vector>

#include "render.h"

int main(int argc, char ** argv) {
	if (argc != 6) {
		fprintf(stderr, "usage: %s MAP.bin PATH.txt OUT.raw ROWS FOCAL\n", argv[0]);
		return 1;
	}
	FILE * f = fopen(argv[1], "rb");
	if (!f) {
		perror(argv[1]);
		return 1;
	}
	std::vector<uint8_t> blob;
	int ch;
	while ((ch = fgetc(f)) != EOF)
		blob.push_back(static_cast<uint8_t>(ch));
	fclose(f);
	if (!renderer::init(blob.data())) {
		fprintf(stderr, "bad map\n");
		return 1;
	}
	const int rows = atoi(argv[4]);
	renderer::set_view(rows, atoi(argv[5]));
	FILE * p = fopen(argv[2], "r");
	FILE * o = fopen(argv[3], "wb");
	if (!p || !o) {
		perror(p ? argv[3] : argv[2]);
		return 1;
	}
	static uint16_t fb[renderer::width * renderer::max_rows];
	double x, y, z;
	int yaw, pitch, n = 0;
	while (fscanf(p, "%lf %lf %lf %d %d", &x, &y, &z, &yaw, &pitch) == 5) {
		renderer::camera c {
			{ static_cast<int32_t>(x * 65536), static_cast<int32_t>(y * 65536), static_cast<int32_t>(z * 65536) },
			yaw,
			pitch
		};
		renderer::render(c, fb);
		for (int i = 0; i < renderer::width * rows; i++)
			fputc(fb[i] & 0xFF, o);
		if (renderer::point_leaf(c.pos) == 0)
			fprintf(stderr, "camera %d is in solid\n", n);
		n++;
	}
	fwrite(renderer::palette(), 2, 256, o);
	fclose(o);
	fclose(p);
	printf("%d frames\n", n);
	return 0;
}
