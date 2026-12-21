// Runs a ROM headless in libmgba: prints the ROM's debug log, and for each "SHOT name" line it
// logs, saves the screen at the end of the next frame as OUTDIR/name.ppm. Stops at "CHECK DONE",
// or after max_frames (default 60000: about seventeen minutes of the GBA's), and saves the
// last screen as OUTDIR/last.ppm. `make check` runs build/check.gba with it.
//
// With a command to record to, it records as a capture card would: every screen, as raw RGBX
// 240 x 160 at the GBA's 59.73 a second, down a pipe to the command (an ffmpeg reading them from
// stdin), and the sound, 48 kHz 16-bit stereo, into OUTDIR/sound.s16. `make demo` records the
// demo ROM so (tools/demo.sh).
//
//   mgba_run ROM.gba OUTDIR [max_frames [record_command]]
#include <stdarg.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include <mgba/core/blip_buf.h>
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
	const int max_frames = argc > 3 ? atoi(argv[3]) : 60000;
	FILE * video = NULL, * sound = NULL;
	if (argc > 4) {
		video = popen(argv[4], "w");
		char path[600];
		snprintf(path, sizeof path, "%s/sound.s16", argv[2]);
		sound = fopen(path, "wb");
		if (!video || !sound) {
			perror(video ? path : argv[4]);
			return 1;
		}
	}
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
	enum { sound_rate = 48000 };
	blip_t * left = core->getAudioChannel(core, 0), * right = core->getAudioChannel(core, 1);
	if (sound) {
		core->setAudioBufferSize(core, 4096);
		blip_set_rates(left, core->frequency(core), sound_rate);
		blip_set_rates(right, core->frequency(core), sound_rate);
	}
	static short samples[2 * 4096];

	int frames = 0;
	for (; frames < max_frames && !done; frames++) {
		core->runFrame(core);
		if (video) {
			fwrite(buf, sizeof(color_t), w * h, video);
			int n;
			while ((n = blip_samples_avail(left)) > 0) {
				if (n > 4096)
					n = 4096;
				blip_read_samples(left, samples, n, 1);
				blip_read_samples(right, samples + 1, n, 1);
				fwrite(samples, sizeof(short), 2 * n, sound);
			}
		}
		if (shot_countdown && --shot_countdown == 0)
			save(argv[2], shot_name, buf, w, h);
	}
	save(argv[2], "last", buf, w, h);
	if (video) {
		pclose(video);
		fclose(sound);
	}
	fprintf(stderr, "%d frames emulated%s\n", frames, done ? "" : " (no CHECK DONE: stopped)");
	core->deinit(core);
	free(buf);
	return 0;
}
