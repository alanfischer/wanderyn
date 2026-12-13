// Wanderyn cathedral, GBA renderer spike.
//
// At boot it renders every benchmark camera in the map, in each of three views (full screen,
// a 32-row status bar, half the rows shown twice), twice each: once timed, once profiled.
// Results go to mGBA's debug log (one line per camera, then a summary per view) and onto the
// screen. Then it is a free-flying camera:
//
//   D-pad up/down     forward / back          L / R          strafe
//   D-pad left/right  turn                    A / B          rise / sink
//   Select + up/down  look up / down          Start          rerun the benchmark
//   Select + L / R    change the view: full screen, status bar, half the rows
#include <stdint.h>

#include "hud.h"
#include "render.h"
#include "tables.h"

extern "C" const uint8_t map_blob[];
extern "C" int main();

#define REG16(a) (*(volatile uint16_t*)(a))
#define REG_DISPCNT REG16(0x04000000)
#define REG_VCOUNT REG16(0x04000006)
#define REG_TM2D REG16(0x04000108)
#define REG_TM2CNT REG16(0x0400010A)
#define REG_TM3D REG16(0x0400010C)
#define REG_TM3CNT REG16(0x0400010E)
#define REG_KEYINPUT REG16(0x04000130)
#define REG_WAITCNT REG16(0x04000204)
#define REG_DEBUG_ENABLE REG16(0x04FFF780)
#define REG_DEBUG_FLAGS REG16(0x04FFF700)
#define DEBUG_STRING ((volatile char*)0x04FFF600)
#define PALETTE ((volatile uint16_t*)0x05000000)

enum {
    KEY_A = 1, KEY_B = 2, KEY_SELECT = 4, KEY_START = 8, KEY_RIGHT = 16, KEY_LEFT = 32,
    KEY_UP = 64, KEY_DOWN = 128, KEY_R = 256, KEY_L = 512
};

constexpr uint32_t CPU_HZ = 16777216;
constexpr int MAX_CAMS = 64;

static uint8_t tex_ram[96 * 1024] __attribute__((section(".ewram_bss")));

static uint32_t cycles() {
    uint32_t hi = REG_TM3D, lo = REG_TM2D, hi2 = REG_TM3D;
    if (hi != hi2) lo = REG_TM2D;
    return (hi2 << 16) | lo;
}

static bool have_log;

// Stack high-water mark: the free IWRAM between .bss and the stack is painted at boot.
extern "C" char __bss_end[];
constexpr uint32_t STACK_TOP = 0x03007F00, PAINT = 0x5AC4C0DE;
static void paint_stack() {
    uint32_t here = (uint32_t)__builtin_frame_address(0) - 64;
    for (uint32_t* p = (uint32_t*)(((uint32_t)__bss_end + 3) & ~3u); (uint32_t)p < here; p++) *p = PAINT;
}
static uint32_t stack_size() { return STACK_TOP - (uint32_t)__bss_end; }
static uint32_t stack_used() {
    uint32_t* p = (uint32_t*)(((uint32_t)__bss_end + 3) & ~3u);
    while ((uint32_t)p < STACK_TOP && *p == PAINT) p++;
    return STACK_TOP - (uint32_t)p;
}

static void log(const char* s) {
    if (!have_log) return;
    int i = 0;
    for (; s[i] && i < 255; i++) DEBUG_STRING[i] = s[i];
    DEBUG_STRING[i] = 0;
    REG_DEBUG_FLAGS = 3 | 0x100;  // info
}

static int shown = 0;
static uint16_t* back() { return (uint16_t*)(0x06000000 + (shown ^ 1) * 0xA000); }
static void flip() {
    while (REG_VCOUNT >= 160) {}
    while (REG_VCOUNT < 160) {}
    shown ^= 1;
    REG_DISPCNT = 4 | 0x400 | (shown ? 0x10 : 0);
}

// "12.3" from cycles per frame.
static char* fps_text(uint32_t cyc, char* out) {
    uint32_t tenths = cyc ? (CPU_HZ * 10u + cyc / 2) / cyc : 0;
    char* p = out;
    hud::utoa(tenths / 10, p);
    while (*p) p++;
    *p++ = '.';
    *p++ = (char)('0' + tenths % 10);
    *p = 0;
    return out;
}

struct View { int rows, focal; const char* name; const char* label; };
static const View VIEWS[] = {
    {160, 120, "full_120x160", "FULL"},
    {128, 120, "bar_120x128", "BAR"},
    {80, 60, "half_120x80", "HALF"},
};
constexpr int NUM_VIEWS = sizeof VIEWS / sizeof VIEWS[0];
static int view = 0;

#define REG_BG2PA REG16(0x04000020)
#define REG_BG2PD REG16(0x04000026)

static void set_view(int v) {
    view = v;
    R::set_view(VIEWS[v].rows, VIEWS[v].focal);
    REG_BG2PA = 0x100;
    REG_BG2PD = VIEWS[v].rows == 80 ? 0x80 : 0x100;  // show each row twice
    // Whatever the view leaves below it is the status bar: black on both pages.
    for (int page = 0; page < 2; page++) {
        uint16_t* fb = (uint16_t*)(0x06000000 + page * 0xA000);
        int from = VIEWS[v].rows == 80 ? R::H : VIEWS[v].rows;
        for (int i = from * R::W; i < R::H * R::W; i++) fb[i] = 0;
    }
}

struct Result { uint32_t cycles, span; };
static Result results[MAX_CAMS] __attribute__((section(".ewram_bss")));
static uint32_t p90_by_view[NUM_VIEWS], median_by_view[NUM_VIEWS];
static int pass_by_view[NUM_VIEWS];

static void sort(uint32_t* a, int n) {
    for (int i = 1; i < n; i++)
        for (int j = i; j > 0 && a[j - 1] > a[j]; j--) { uint32_t t = a[j]; a[j] = a[j - 1]; a[j - 1] = t; }
}

// Text buffers live here, not on the stack: IWRAM's stack is about 2 KB.
static char line[220] __attribute__((section(".ewram_bss")));
static char num[16] __attribute__((section(".ewram_bss")));
static uint32_t sorted[MAX_CAMS] __attribute__((section(".ewram_bss")));

static void bench_view(int v) {
    set_view(v);
    int n = R::num_cameras();
    if (n > MAX_CAMS) n = MAX_CAMS;
    char* p = hud::cat(line, "VIEW ");
    hud::cat(p, VIEWS[v].name);
    log(line);
    log("cam cycles span_cycles leaves nodes occluded tried drawn affine spans segments pixels "
        "| mark walk face edge cover setup span fill");
    for (int i = 0; i < n; i++) {
        R::Camera c = R::camera(i);
        R::profile = false;
        uint32_t t0 = cycles();
        R::render(c, back());
        uint32_t t = cycles() - t0;
        R::profile = true;
        R::render(c, back());
        R::profile = false;
        results[i] = {t, R::stats.cycles[R::P_SPAN]};
        const R::Stats& s = R::stats;
        p = line;
        uint32_t fields[] = {(uint32_t)i, t, s.cycles[R::P_SPAN], s.leaves_visible, s.nodes_walked,
                             s.nodes_occluded, s.faces_tried, s.faces_drawn, s.faces_affine, s.spans, s.segments, s.pixels};
        for (unsigned k = 0; k < sizeof fields / sizeof fields[0]; k++) {
            if (k) p = hud::cat(p, " ");
            p = hud::cat(p, hud::utoa(fields[k], num));
        }
        p = hud::cat(p, " |");
        for (int k = 0; k < R::P_COUNT; k++) {
            p = hud::cat(p, " ");
            p = hud::cat(p, hud::utoa(s.cycles[k], num));
        }
        log(line);
        p = hud::cat(line, VIEWS[v].label);
        p = hud::cat(p, " ");
        p = hud::cat(p, hud::utoa(i + 1, num));
        p = hud::cat(p, "/");
        hud::cat(p, hud::utoa(n, num));
        hud::text(back(), 2, 2, line);
        flip();
        p = hud::cat(line, "SHOW ");
        hud::cat(p, hud::utoa(v * 100 + i, num));
        log(line);
    }
    uint64_t sum = 0, span_sum = 0;
    for (int i = 0; i < n; i++) {
        sorted[i] = results[i].cycles;
        sum += results[i].cycles;
        span_sum += results[i].span;
    }
    sort(sorted, n);
    uint32_t median = sorted[n / 2];
    uint32_t p90 = sorted[(n * 9 + 9) / 10 - 1];        // 90% of cameras are at least this fast
    uint32_t worst = sorted[n - 1];
    int at15 = 0;
    for (int i = 0; i < n; i++) at15 += sorted[i] * 15 <= CPU_HZ;
    p90_by_view[v] = p90;
    median_by_view[v] = median;
    pass_by_view[v] = at15 * 10 >= n * 9;
    p = hud::cat(line, "SUMMARY view ");
    p = hud::cat(p, VIEWS[v].name);
    p = hud::cat(p, " cameras ");
    p = hud::cat(p, hud::utoa(n, num));
    p = hud::cat(p, " median_fps ");
    p = hud::cat(p, fps_text(median, num));
    p = hud::cat(p, " p90_fps ");
    p = hud::cat(p, fps_text(p90, num));
    p = hud::cat(p, " worst_fps ");
    p = hud::cat(p, fps_text(worst, num));
    p = hud::cat(p, " mean_cycles ");
    p = hud::cat(p, hud::utoa((uint32_t)(sum / n), num));
    p = hud::cat(p, " span_share_pct ");
    p = hud::cat(p, hud::utoa((uint32_t)(span_sum * 100 / sum), num));
    p = hud::cat(p, " at_15fps ");
    p = hud::cat(p, hud::utoa(at15, num));
    p = hud::cat(p, pass_by_view[v] ? " PASS" : " FAIL");
    log(line);
}

static void bench() {
    for (int v = 0; v < NUM_VIEWS; v++) bench_view(v);
    // On screen: a frame, with the results over it.
    set_view(0);
    uint16_t* fb = back();
    R::render(R::camera(0), fb);
    int y = 20;
    hud::text(fb, 4, y, "VIEW  MEDIAN  90%"); y += 14;
    for (int v = 0; v < NUM_VIEWS; v++) {
        char* p = hud::cat(line, VIEWS[v].label);
        while (p < line + 6) *p++ = ' ';
        p = hud::cat(p, fps_text(median_by_view[v], num));
        while (p < line + 14) *p++ = ' ';
        p = hud::cat(p, fps_text(p90_by_view[v], num));
        hud::cat(p, pass_by_view[v] ? " OK" : "");
        hud::text(fb, 4, y, line);
        y += 14;
    }
    hud::text(fb, 4, y + 6, "FPS. OK: 90% AT 15+");
    hud::text(fb, 4, y + 26, "PRESS A");
    flip();
    char* p = hud::cat(line, "STACK used ");
    p = hud::cat(p, hud::utoa(stack_used(), num));
    p = hud::cat(p, " of ");
    hud::cat(p, hud::utoa(stack_size(), num));
    log(line);
    log("BENCH DONE");
}

static uint16_t keys() { return (uint16_t)(~REG_KEYINPUT & 0x3FF); }

int main() {
    paint_stack();
    REG_WAITCNT = 0x4317;                 // ROM 3/1 wait states, prefetch on: what carts run at
    REG_DEBUG_ENABLE = 0xC0DE;
    have_log = REG_DEBUG_ENABLE == 0x1DEA;
    REG_TM2CNT = 0;
    REG_TM3CNT = 0;
    REG_TM3CNT = 0x84;                    // count TM2 overflows
    REG_TM2CNT = 0x80;                    // every cycle
    R::clock = cycles;

    if (!R::init(map_blob, tex_ram)) {
        log("map blob rejected");
        for (;;) {}
    }
    const uint16_t* pal = R::palette();
    for (int i = 0; i < 256; i++) PALETTE[i] = pal[i];
    REG_DISPCNT = 4 | 0x400;

    bench();
    while (!(keys() & (KEY_A | KEY_START))) {}
    while (keys()) {}

    R::Camera cam = R::camera(0);
    int32_t yaw8 = cam.yaw << 8, pitch8 = cam.pitch << 8;
    uint32_t last = cycles(), frame_cycles = CPU_HZ / 15;
    for (;;) {
        uint16_t k = keys();
        if (k & KEY_START) {
            while (keys()) {}
            bench();
            while (!(keys() & (KEY_A | KEY_START))) {}
            while (keys()) {}
            last = cycles();
            continue;
        }
        uint32_t dt = frame_cycles > CPU_HZ / 4 ? CPU_HZ / 4 : frame_cycles;
        int32_t turn = (int32_t)(dt >> 7);    // half a turn a second, in Q8 angle units
        int32_t step = (int32_t)dt;           // 256 map units a second, in Q16
        if ((k & KEY_SELECT) && (k & (KEY_L | KEY_R))) {
            set_view((view + (k & KEY_R ? 1 : NUM_VIEWS - 1)) % NUM_VIEWS);
            while (keys() & (KEY_L | KEY_R)) {}
            k &= ~(KEY_L | KEY_R);
        }
        if (k & KEY_SELECT) {
            if (k & KEY_UP) pitch8 += turn / 2;
            if (k & KEY_DOWN) pitch8 -= turn / 2;
            if (pitch8 > (200 << 8)) pitch8 = 200 << 8;
            if (pitch8 < -(200 << 8)) pitch8 = -(200 << 8);
        } else {
            if (k & KEY_LEFT) yaw8 += turn;
            if (k & KEY_RIGHT) yaw8 -= turn;
        }
        cam.yaw = (yaw8 >> 8) & 1023;
        cam.pitch = pitch8 >> 8;
        int32_t cy = SIN_Q14[cam.yaw + 256], sy = SIN_Q14[cam.yaw];
        int32_t cp = SIN_Q14[(cam.pitch & 1023) + 256], sp = SIN_Q14[cam.pitch & 1023];
        int32_t fwd = 0, side = 0, up = 0;
        if (!(k & KEY_SELECT)) {
            if (k & KEY_UP) fwd += step;
            if (k & KEY_DOWN) fwd -= step;
        }
        if (k & KEY_R) side += step;
        if (k & KEY_L) side -= step;
        if (k & KEY_A) up += step;
        if (k & KEY_B) up -= step;
        // forward = (cy cp, sy cp, sp), right = (sy, -cy, 0)
        cam.pos[0] += (int32_t)(((int64_t)fwd * ((cy * cp) >> 14) + (int64_t)side * sy) >> 14);
        cam.pos[1] += (int32_t)(((int64_t)fwd * ((sy * cp) >> 14) - (int64_t)side * cy) >> 14);
        cam.pos[2] += (int32_t)(((int64_t)fwd * sp) >> 14) + up;

        uint32_t t0 = cycles();
        R::render(cam, back());
        uint32_t render_cycles = cycles() - t0;
        char* p = hud::cat(line, fps_text(frame_cycles, num));
        p = hud::cat(p, " FPS ");
        hud::cat(p, hud::utoa(render_cycles / 16777, num));
        p = line;
        while (*p) p++;
        p = hud::cat(p, "MS ");
        hud::cat(p, VIEWS[view].label);
        hud::text(back(), 2, 2, line);
        flip();
        uint32_t now = cycles();
        frame_cycles = now - last;
        last = now;
    }
}
