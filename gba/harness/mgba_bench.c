// Runs the ROM headless in libmgba: prints its debug log (the benchmark's per-camera lines and
// summary) and saves the frame shown for each camera as SHOTDIR/shotVNN.ppm (V: the view),
// the results screen as shot999.ppm, and a frame of flying (A, then forward and left) as
// shot998.ppm.
//
//   mgba_bench ROM.gba SHOTDIR [max_frames]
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

static int shot_pending = -1, shot_countdown = 0, done = 0;

static void on_log(struct mLogger* logger, int category, enum mLogLevel level, const char* format,
                   va_list args) {
    (void)logger;
    const char* name = mLogCategoryName(category);
    if (!name || !strstr(name, "Debug")) return;   // only the ROM's own messages
    char msg[512];
    vsnprintf(msg, sizeof msg, format, args);
    if (strncmp(msg, "SHOW ", 5) == 0) {
        shot_pending = atoi(msg + 5);
        shot_countdown = 2;
        return;
    }
    printf("%s\n", msg);
    fflush(stdout);
    if (strcmp(msg, "BENCH DONE") == 0) done = 1;
}

static void save(const char* dir, int i, const color_t* buf, unsigned w, unsigned h) {
    char path[512];
    snprintf(path, sizeof path, "%s/shot%03d.ppm", dir, i);
    FILE* f = fopen(path, "wb");
    if (!f) return;
    fprintf(f, "P6\n%u %u\n255\n", w, h);
    for (unsigned k = 0; k < w * h; k++) {
        uint32_t c = buf[k];
        unsigned char rgb[3] = {(unsigned char)(c & 0xFF), (unsigned char)((c >> 8) & 0xFF),
                                (unsigned char)((c >> 16) & 0xFF)};
        fwrite(rgb, 3, 1, f);
    }
    fclose(f);
}

int main(int argc, char** argv) {
    if (argc < 3) { fprintf(stderr, "usage: %s ROM SHOTDIR [max_frames]\n", argv[0]); return 2; }
    int max_frames = argc > 3 ? atoi(argv[3]) : 20000;
    char cmd[600];
    snprintf(cmd, sizeof cmd, "mkdir -p '%s'", argv[2]);
    if (system(cmd)) return 1;

    struct mLogger logger = {.log = on_log, .filter = NULL};
    mLogSetDefaultLogger(&logger);

    struct mCore* core = mCoreFind(argv[1]);
    if (!core || !core->init(core)) { fprintf(stderr, "no core for %s\n", argv[1]); return 1; }
    mCoreInitConfig(core, NULL);
    unsigned w, h;
    core->desiredVideoDimensions(core, &w, &h);
    color_t* buf = calloc(w * h, sizeof(color_t));
    core->setVideoBuffer(core, buf, w);
    if (!mCoreLoadFile(core, argv[1])) { fprintf(stderr, "cannot load %s\n", argv[1]); return 1; }
    core->reset(core);

    int frames = 0;
    for (; frames < max_frames && !done; frames++) {
        core->runFrame(core);
        if (shot_pending >= 0 && --shot_countdown <= 0) {
            save(argv[2], shot_pending, buf, w, h);
            shot_pending = -1;
        }
    }
    for (int i = 0; i < 3; i++) core->runFrame(core);   // the summary screen
    save(argv[2], 999, buf, w, h);
    // Then fly: press A to leave the results, hold forward and left, and keep a frame.
    if (done) {
        core->setKeys(core, 1);                              // A
        for (int i = 0; i < 4; i++) core->runFrame(core);
        core->setKeys(core, 0);
        for (int i = 0; i < 4; i++) core->runFrame(core);
        core->setKeys(core, (1 << 6) | (1 << 5));            // up + left
        for (int i = 0; i < 90; i++) core->runFrame(core);
        core->setKeys(core, 0);
        for (int i = 0; i < 6; i++) core->runFrame(core);
        save(argv[2], 998, buf, w, h);
    }
    fprintf(stderr, "%d frames emulated%s\n", frames, done ? "" : " (no BENCH DONE: timed out)");
    core->deinit(core);
    free(buf);
    return done ? 0 : 1;
}
