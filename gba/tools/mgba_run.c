// Runs a ROM headless in libmgba: prints the ROM's debug log, and for each "SHOT name" line it
// logs, saves the screen at the end of the next frame as OUTDIR/name.ppm. Stops at "CHECK DONE",
// or after max_frames (default 20000: about five and a half minutes of the GBA's), and saves the
// last screen as OUTDIR/last.ppm. `make check` runs build/check.gba with it.
//
//   mgba_run ROM.gba OUTDIR [max_frames]
#include <stdarg.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include <mgba/core/config.h>
#include <mgba/core/core.h>
#include <mgba/core/log.h>

static char shot_name[64];
static int shot_countdown = 0, done = 0;

static void on_log(struct mLogger * logger, int category, enum mLogLevel level, const char * format, va_list args) {
	(void)logger;
	(void)level;
	const char * name = mLogCategoryName(category);
	if (!name || !strstr(name, "Debug"))
		return; // only the ROM's own messages
	char msg[512];
	vsnprintf(msg, sizeof msg, format, args);
	if (strncmp(msg, "SHOT ", 5) == 0) {
		snprintf(shot_name, sizeof shot_name, "%.63s", msg + 5);
		shot_countdown = 2; // the frame in which it was logged ends showing it; save after the next
		return;
	}
	printf("%s\n", msg);
	fflush(stdout);
	if (strcmp(msg, "CHECK DONE") == 0)
		done = 1;
}

static void save(const char * dir, const char * name, const color_t * buf, unsigned w, unsigned h) {
	char path[600];
	snprintf(path, sizeof path, "%s/%s.ppm", dir, name);
	FILE * f = fopen(path, "wb");
	if (!f) {
		perror(path);
		return;
	}
	fprintf(f, "P6\n%u %u\n255\n", w, h);
	for (unsigned k = 0; k < w * h; k++) {
		uint32_t c = buf[k];
		unsigned char rgb[3] = { (unsigned char)(c & 0xFF), (unsigned char)((c >> 8) & 0xFF),
		                         (unsigned char)((c >> 16) & 0xFF) };
		fwrite(rgb, 3, 1, f);
	}
	fclose(f);
}

int main(int argc, char ** argv) {
	if (argc < 3) {
		fprintf(stderr, "usage: %s ROM OUTDIR [max_frames]\n", argv[0]);
		return 2;
	}
	const int max_frames = argc > 3 ? atoi(argv[3]) : 20000;
	struct mLogger logger = { .log = on_log, .filter = NULL };
	mLogSetDefaultLogger(&logger);

	struct mCore * core = mCoreFind(argv[1]);
	if (!core || !core->init(core)) {
		fprintf(stderr, "no core for %s\n", argv[1]);
		return 1;
	}
	mCoreInitConfig(core, NULL);
	unsigned w, h;
	core->desiredVideoDimensions(core, &w, &h);
	color_t * buf = calloc(w * h, sizeof(color_t));
	core->setVideoBuffer(core, buf, w);
	if (!mCoreLoadFile(core, argv[1])) {
		fprintf(stderr, "cannot load %s\n", argv[1]);
		return 1;
	}
	core->reset(core);

	int frames = 0;
	for (; frames < max_frames && !done; frames++) {
		core->runFrame(core);
		if (shot_countdown && --shot_countdown == 0)
			save(argv[2], shot_name, buf, w, h);
	}
	save(argv[2], "last", buf, w, h);
	fprintf(stderr, "%d frames emulated%s\n", frames, done ? "" : " (no CHECK DONE: stopped)");
	core->deinit(core);
	free(buf);
	return 0;
}
