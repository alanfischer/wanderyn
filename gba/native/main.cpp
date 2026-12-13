// The renderer on a PC: renders the map's benchmark cameras (or one given camera) to PPM files
// at the GBA's 240 x 160, and prints what each frame cost in faces, spans and pixels. The
// renderer is integer-only, so these are the GBA's pixels.
//
//   native MAP.bin OUTDIR                     every benchmark camera
//   native MAP.bin OUTDIR x y z yaw pitch     one camera (map units, 1024 angles to a turn)
#include <stdio.h>
#include <stdlib.h>
#include <vector>

#include "hud.h"
#include "render.h"

static void write_ppm(const char * path, const uint16_t * fb, const uint16_t * pal) {
	FILE * f = fopen(path, "wb");
	fprintf(f, "P6\n240 160\n255\n");
	for (int i = 0; i < renderer::width * renderer::max_rows; i++) {
		uint16_t c = pal[fb[i] & 0xFF];
		unsigned char rgb[3] = { static_cast<unsigned char>((c & 31) << 3),
		                         static_cast<unsigned char>(((c >> 5) & 31) << 3),
		                         static_cast<unsigned char>(((c >> 10) & 31) << 3) };
		fwrite(rgb, 3, 1, f);
		fwrite(rgb, 3, 1, f);
	}
	fclose(f);
}

int main(int argc, char ** argv) {
	if (argc < 3) {
		fprintf(stderr, "usage: %s MAP.bin OUTDIR [x y z yaw pitch]\n", argv[0]);
		return 2;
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
	if (!renderer::init(blob.data(), nullptr)) {
		fprintf(stderr, "bad map\n");
		return 1;
	}
	renderer::profile = true; // for the span and pixel counts
	std::vector<renderer::camera> cams;
	if (argc >= 8) {
		renderer::camera c { { static_cast<int32_t>(atof(argv[3]) * 65536),
		                       static_cast<int32_t>(atof(argv[4]) * 65536),
		                       static_cast<int32_t>(atof(argv[5]) * 65536) },
		                     atoi(argv[6]),
		                     atoi(argv[7]) };
		cams.push_back(c);
	} else {
		for (int i = 0; i < renderer::num_cameras(); i++)
			cams.push_back(renderer::get_camera(i));
	}
	static uint16_t fb[renderer::width * renderer::max_rows];
	printf("cam leaf leaves nodes occluded tried drawn affine spans segs pixels\n");
	for (size_t i = 0; i < cams.size(); i++) {
		renderer::render(cams[i], fb);
		const renderer::frame_stats & s = renderer::stats;
		printf("%zu %d %u %u %u %u %u %u %u %u %u\n",
		       i,
		       renderer::point_leaf(cams[i].pos),
		       s.leaves_visible,
		       s.nodes_walked,
		       s.nodes_occluded,
		       s.faces_tried,
		       s.faces_drawn,
		       s.faces_affine,
		       s.spans,
		       s.segments,
		       s.pixels);
		char path[512];
		snprintf(path, sizeof path, "%s/cam%02zu.ppm", argv[2], i);
		write_ppm(path, fb, renderer::palette());
	}
	return 0;
}
