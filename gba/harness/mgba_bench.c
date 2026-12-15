// Runs the ROM headless in libmgba: prints its debug log (the benchmark's per-camera lines and
// summary) and saves the frame shown for each camera as SHOTDIR/shotVNN.ppm (V: the view),
// the results screen as shot999.ppm, and a frame of flying (A, then forward and left) as
// shot998.ppm.
//
//   mgba_bench ROM.gba SHOTDIR [max_frames]
//   mgba_bench --profile ROM.gba OUTDIR [max_frames]
//
// With --profile, between the ROM's "PROFILE START name" and "PROFILE STOP" log lines it steps
// the CPU an instruction at a time and samples the program counter every 64 cycles, writing
// OUTDIR/profile_name.txt: one "address samples" line per address (tools/profile.py names them).
// Regions under the same name add up, so a ROM can profile a chosen subset of its work.
//
// Timings come from the ROM itself (timer 2+3 counting CPU cycles), so they are mGBA's model of
// the hardware: wait states, prefetch and the ARM7's cycle counts.
#include <stdarg.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include <mgba/core/config.h>
#include <mgba/core/core.h>
#include <mgba/core/log.h>
#include <mgba/core/timing.h>
#include <mgba/internal/arm/arm.h>

static int shot_pending = -1, shot_countdown = 0, done = 0;

// Profiling: PC samples by address, ROM (0x08...) and IWRAM (0x03...) only.
enum { profile_interval = 64, rom_slots = 1 << 20, iwram_slots = 1 << 14 };
static int profiling = 0;
static char profile_name[64];
static uint32_t *rom_samples, *iwram_samples;

static void on_log(struct mLogger * logger, int category, enum mLogLevel level, const char * format, va_list args) {
	(void)logger;
	const char * name = mLogCategoryName(category);
	if (!name || !strstr(name, "Debug"))
		return; // only the ROM's own messages
	char msg[512];
	vsnprintf(msg, sizeof msg, format, args);
	if (strncmp(msg, "PROFILE START ", 14) == 0) {
		if (!rom_samples)
			return; // not profiling
		if (strcmp(profile_name, msg + 14) != 0) { // a new name starts afresh; the same one adds up
			memset(rom_samples, 0, rom_slots * sizeof *rom_samples);
			memset(iwram_samples, 0, iwram_slots * sizeof *iwram_samples);
		}
		snprintf(profile_name, sizeof profile_name, "%.63s", msg + 14);
		profiling = 1;
		return;
	}
	if (strcmp(msg, "PROFILE STOP") == 0) {
		if (!rom_samples)
			return;
		profiling = 2; // written out by the main loop
		return;
	}
	if (strncmp(msg, "SHOW ", 5) == 0) {
		shot_pending = atoi(msg + 5);
		shot_countdown = 2;
		return;
	}
	printf("%s\n", msg);
	fflush(stdout);
	if (strcmp(msg, "BENCH DONE") == 0)
		done = 1;
}

static void save(const char * dir, int i, const color_t * buf, unsigned w, unsigned h) {
	char path[512];
	snprintf(path, sizeof path, "%s/shot%03d.ppm", dir, i);
	FILE * f = fopen(path, "wb");
	if (!f)
		return;
	fprintf(f, "P6\n%u %u\n255\n", w, h);
	for (unsigned k = 0; k < w * h; k++) {
		uint32_t c = buf[k];
		unsigned char rgb[3] = { (unsigned char)(c & 0xFF),
		                         (unsigned char)((c >> 8) & 0xFF),
		                         (unsigned char)((c >> 16) & 0xFF) };
		fwrite(rgb, 3, 1, f);
	}
	fclose(f);
}

static void write_profile(const char * dir) {
	char path[600];
	snprintf(path, sizeof path, "%s/profile_%s.txt", dir, profile_name);
	FILE * f = fopen(path, "w");
	if (f) {
		for (uint32_t i = 0; i < rom_slots; i++)
			if (rom_samples[i])
				fprintf(f, "%08x %u\n", 0x08000000u + i * 2, rom_samples[i]);
		for (uint32_t i = 0; i < iwram_slots; i++)
			if (iwram_samples[i])
				fprintf(f, "%08x %u\n", 0x03000000u + i * 2, iwram_samples[i]);
		fclose(f);
	}
}

// Runs one frame's worth of cycles an instruction at a time, sampling the PC.
static void run_profiled(struct mCore * core, const char * dir) {
	struct ARMCore * cpu = core->cpu;
	uint64_t end = mTimingGlobalTime(core->timing) + (uint64_t)core->frameCycles(core);
	uint64_t next = mTimingGlobalTime(core->timing) + profile_interval;
	while (mTimingGlobalTime(core->timing) < end && profiling == 1) {
		core->step(core);
		uint64_t now = mTimingGlobalTime(core->timing);
		while (now >= next) {
			uint32_t pc = (uint32_t)cpu->gprs[ARM_PC] - (cpu->executionMode == MODE_THUMB ? 4 : 8);
			if (pc >= 0x08000000u && pc < 0x08000000u + rom_slots * 2)
				rom_samples[(pc - 0x08000000u) / 2]++;
			else if (pc >= 0x03000000u && pc < 0x03000000u + iwram_slots * 2)
				iwram_samples[(pc - 0x03000000u) / 2]++;
			next += profile_interval;
		}
	}
	if (profiling == 2) {
		write_profile(dir);
		profiling = 0;
	}
}

int main(int argc, char ** argv) {
	int profile = argc > 1 && strcmp(argv[1], "--profile") == 0;
	if (profile) {
		argv++;
		argc--;
		rom_samples = calloc(rom_slots, sizeof *rom_samples);
		iwram_samples = calloc(iwram_slots, sizeof *iwram_samples);
	}
	if (argc < 3) {
		fprintf(stderr, "usage: %s [--profile] ROM DIR [max_frames]\n", argv[0]);
		return 2;
	}
	int max_frames = argc > 3 ? atoi(argv[3]) : 20000;
	char cmd[600];
	snprintf(cmd, sizeof cmd, "mkdir -p '%s'", argv[2]);
	if (system(cmd))
		return 1;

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
		if (profiling)
			run_profiled(core, argv[2]);
		else
			core->runFrame(core);
		if (shot_pending >= 0 && --shot_countdown <= 0) {
			save(argv[2], shot_pending, buf, w, h);
			shot_pending = -1;
		}
	}
	for (int i = 0; i < 3; i++)
		core->runFrame(core); // the summary screen
	save(argv[2], 999, buf, w, h);
	// Then fly: press A to leave the results, hold forward and left, and keep a frame.
	if (done && !profile) {
		core->setKeys(core, 1); // A
		for (int i = 0; i < 4; i++)
			core->runFrame(core);
		core->setKeys(core, 0);
		for (int i = 0; i < 4; i++)
			core->runFrame(core);
		core->setKeys(core, (1 << 6) | (1 << 5)); // up + left
		for (int i = 0; i < 90; i++)
			core->runFrame(core);
		core->setKeys(core, 0);
		for (int i = 0; i < 6; i++)
			core->runFrame(core);
		save(argv[2], 998, buf, w, h);
	}
	fprintf(stderr, "%d frames emulated%s\n", frames, done ? "" : " (no BENCH DONE: timed out)");
	core->deinit(core);
	free(buf);
	return done ? 0 : 1;
}
