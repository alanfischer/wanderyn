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

#define REG16(a) (*reinterpret_cast<volatile uint16_t *>(a))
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
#define DEBUG_STRING (reinterpret_cast<volatile char *>(0x04FFF600))
#define PALETTE (reinterpret_cast<volatile uint16_t *>(0x05000000))

enum key_bits {
	key_a = 1,
	key_b = 2,
	key_select = 4,
	key_start = 8,
	key_right = 16,
	key_left = 32,
	key_up = 64,
	key_down = 128,
	key_r = 256,
	key_l = 512
};

constexpr uint32_t cpu_hz = 16777216;
constexpr int max_cams = 64;

static uint8_t tex_ram[96 * 1024] __attribute__((section(".ewram_bss")));

static uint32_t cycles() {
	uint32_t hi = REG_TM3D, lo = REG_TM2D, hi2 = REG_TM3D;
	if (hi != hi2)
		lo = REG_TM2D;
	return (hi2 << 16) | lo;
}

static bool have_log;

// Stack high-water mark: the free IWRAM between .bss and the stack is painted at boot.
extern "C" char __bss_end[];
constexpr uint32_t stack_top = 0x03007F00, paint_word = 0x5AC4C0DE;
static void paint_stack() {
	uint32_t here = reinterpret_cast<uint32_t>(__builtin_frame_address(0)) - 64;
	for (uint32_t * p = reinterpret_cast<uint32_t *>((reinterpret_cast<uint32_t>(__bss_end) + 3) & ~3u);
	     reinterpret_cast<uint32_t>(p) < here;
	     p++)
		*p = paint_word;
}
static uint32_t stack_size() { return stack_top - reinterpret_cast<uint32_t>(__bss_end); }
static uint32_t stack_used() {
	uint32_t * p = reinterpret_cast<uint32_t *>((reinterpret_cast<uint32_t>(__bss_end) + 3) & ~3u);
	while (reinterpret_cast<uint32_t>(p) < stack_top && *p == paint_word)
		p++;
	return stack_top - reinterpret_cast<uint32_t>(p);
}

static void log(const char * s) {
	if (!have_log)
		return;
	int i = 0;
	for (; s[i] && i < 255; i++)
		DEBUG_STRING[i] = s[i];
	DEBUG_STRING[i] = 0;
	REG_DEBUG_FLAGS = 3 | 0x100; // info
}

static int shown = 0;
static uint16_t * back() { return reinterpret_cast<uint16_t *>(0x06000000 + (shown ^ 1) * 0xA000); }
static void flip() {
	while (REG_VCOUNT >= 160) {
	}
	while (REG_VCOUNT < 160) {
	}
	shown ^= 1;
	REG_DISPCNT = 4 | 0x400 | (shown ? 0x10 : 0);
}

// "12.3" from cycles per frame.
static char * fps_text(uint32_t cyc, char * out) {
	uint32_t tenths = cyc ? (cpu_hz * 10u + cyc / 2) / cyc : 0;
	char * p = out;
	hud::utoa(tenths / 10, p);
	while (*p)
		p++;
	*p++ = '.';
	*p++ = static_cast<char>('0' + tenths % 10);
	*p = 0;
	return out;
}

struct view_config {
	int rows, focal;
	const char * name;
	const char * label;
};
static const view_config views[] = {
	{ 160, 120, "full_120x160", "FULL" },
	{ 128, 120, "bar_120x128", "BAR" },
	{ 80, 60, "half_120x80", "HALF" },
};
constexpr int num_views = sizeof views / sizeof views[0];
static int view = 0;

#define REG_BG2PA REG16(0x04000020)
#define REG_BG2PD REG16(0x04000026)

static void set_view(int v) {
	view = v;
	renderer::set_view(views[v].rows, views[v].focal);
	REG_BG2PA = 0x100;
	REG_BG2PD = views[v].rows == 80 ? 0x80 : 0x100; // show each row twice
	// Whatever the view leaves below it is the status bar: black on both pages.
	for (int page = 0; page < 2; page++) {
		uint16_t * fb = reinterpret_cast<uint16_t *>(0x06000000 + page * 0xA000);
		int from = views[v].rows == 80 ? renderer::max_rows : views[v].rows;
		for (int i = from * renderer::width; i < renderer::max_rows * renderer::width; i++)
			fb[i] = 0;
	}
}

struct bench_result {
	uint32_t cycles, span;
};
static bench_result results[max_cams] __attribute__((section(".ewram_bss")));
static uint32_t p90_by_view[num_views], median_by_view[num_views];
static int pass_by_view[num_views];

static void sort(uint32_t * a, int n) {
	for (int i = 1; i < n; i++)
		for (int j = i; j > 0 && a[j - 1] > a[j]; j--) {
			uint32_t t = a[j];
			a[j] = a[j - 1];
			a[j - 1] = t;
		}
}

// Text buffers live here, not on the stack: IWRAM's stack is about 2 KB.
static char line[220] __attribute__((section(".ewram_bss")));
static char num[16] __attribute__((section(".ewram_bss")));
static uint32_t sorted[max_cams] __attribute__((section(".ewram_bss")));

static void bench_view(int v) {
	set_view(v);
	int n = renderer::num_cameras();
	if (n > max_cams)
		n = max_cams;
	char * p = hud::cat(line, "VIEW ");
	hud::cat(p, views[v].name);
	log(line);
	log("cam cycles span_cycles leaves nodes occluded tried drawn affine spans segments pixels "
	    "| mark walk face edge cover setup span fill");
	for (int i = 0; i < n; i++) {
		renderer::camera c = renderer::get_camera(i);
		renderer::profile = false;
		uint32_t t0 = cycles();
		renderer::render(c, back());
		uint32_t t = cycles() - t0;
		renderer::profile = true;
		renderer::render(c, back());
		renderer::profile = false;
		results[i] = { t, renderer::stats.cycles[renderer::prof_span] };
		const renderer::frame_stats & s = renderer::stats;
		p = line;
		uint32_t fields[] = { static_cast<uint32_t>(i),
		                      t,
		                      s.cycles[renderer::prof_span],
		                      s.leaves_visible,
		                      s.nodes_walked,
		                      s.nodes_occluded,
		                      s.faces_tried,
		                      s.faces_drawn,
		                      s.faces_affine,
		                      s.spans,
		                      s.segments,
		                      s.pixels };
		for (unsigned k = 0; k < sizeof fields / sizeof fields[0]; k++) {
			if (k)
				p = hud::cat(p, " ");
			p = hud::cat(p, hud::utoa(fields[k], num));
		}
		p = hud::cat(p, " |");
		for (int k = 0; k < renderer::prof_count; k++) {
			p = hud::cat(p, " ");
			p = hud::cat(p, hud::utoa(s.cycles[k], num));
		}
		log(line);
		p = hud::cat(line, views[v].label);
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
	uint32_t p90 = sorted[(n * 9 + 9) / 10 - 1]; // 90% of cameras are at least this fast
	uint32_t worst = sorted[n - 1];
	int at15 = 0;
	for (int i = 0; i < n; i++)
		at15 += sorted[i] * 15 <= cpu_hz;
	p90_by_view[v] = p90;
	median_by_view[v] = median;
	pass_by_view[v] = at15 * 10 >= n * 9;
	p = hud::cat(line, "SUMMARY view ");
	p = hud::cat(p, views[v].name);
	p = hud::cat(p, " cameras ");
	p = hud::cat(p, hud::utoa(n, num));
	p = hud::cat(p, " median_fps ");
	p = hud::cat(p, fps_text(median, num));
	p = hud::cat(p, " p90_fps ");
	p = hud::cat(p, fps_text(p90, num));
	p = hud::cat(p, " worst_fps ");
	p = hud::cat(p, fps_text(worst, num));
	p = hud::cat(p, " mean_cycles ");
	p = hud::cat(p, hud::utoa(static_cast<uint32_t>(sum / n), num));
	p = hud::cat(p, " span_share_pct ");
	p = hud::cat(p, hud::utoa(static_cast<uint32_t>(span_sum * 100 / sum), num));
	p = hud::cat(p, " at_15fps ");
	p = hud::cat(p, hud::utoa(at15, num));
	p = hud::cat(p, pass_by_view[v] ? " PASS" : " FAIL");
	log(line);
}

static void bench() {
	for (int v = 0; v < num_views; v++)
		bench_view(v);
	// On screen: a frame, with the results over it.
	set_view(0);
	uint16_t * fb = back();
	renderer::render(renderer::get_camera(0), fb);
	int y = 20;
	hud::text(fb, 4, y, "VIEW  MEDIAN  90%");
	y += 14;
	for (int v = 0; v < num_views; v++) {
		char * p = hud::cat(line, views[v].label);
		while (p < line + 6)
			*p++ = ' ';
		p = hud::cat(p, fps_text(median_by_view[v], num));
		while (p < line + 14)
			*p++ = ' ';
		p = hud::cat(p, fps_text(p90_by_view[v], num));
		hud::cat(p, pass_by_view[v] ? " OK" : "");
		hud::text(fb, 4, y, line);
		y += 14;
	}
	hud::text(fb, 4, y + 6, "FPS. OK: 90% AT 15+");
	hud::text(fb, 4, y + 26, "PRESS A");
	flip();
	char * p = hud::cat(line, "STACK used ");
	p = hud::cat(p, hud::utoa(stack_used(), num));
	p = hud::cat(p, " of ");
	hud::cat(p, hud::utoa(stack_size(), num));
	log(line);
	log("BENCH DONE");
}

static uint16_t keys() { return static_cast<uint16_t>(~REG_KEYINPUT & 0x3FF); }

int main() {
	paint_stack();
	REG_WAITCNT = 0x4317; // ROM 3/1 wait states, prefetch on: what carts run at
	REG_DEBUG_ENABLE = 0xC0DE;
	have_log = REG_DEBUG_ENABLE == 0x1DEA;
	REG_TM2CNT = 0;
	REG_TM3CNT = 0;
	REG_TM3CNT = 0x84; // count TM2 overflows
	REG_TM2CNT = 0x80; // every cycle
	renderer::clock = cycles;

	if (!renderer::init(map_blob, tex_ram)) {
		log("map blob rejected");
		for (;;) {
		}
	}
	const uint16_t * pal = renderer::palette();
	for (int i = 0; i < 256; i++)
		PALETTE[i] = pal[i];
	REG_DISPCNT = 4 | 0x400;

	bench();
	while (!(keys() & (key_a | key_start))) {
	}
	while (keys()) {
	}

	renderer::camera cam = renderer::get_camera(0);
	int32_t yaw8 = cam.yaw << 8, pitch8 = cam.pitch << 8;
	uint32_t last = cycles(), frame_cycles = cpu_hz / 15;
	for (;;) {
		uint16_t k = keys();
		if (k & key_start) {
			while (keys()) {
			}
			bench();
			while (!(keys() & (key_a | key_start))) {
			}
			while (keys()) {
			}
			last = cycles();
			continue;
		}
		uint32_t dt = frame_cycles > cpu_hz / 4 ? cpu_hz / 4 : frame_cycles;
		int32_t turn = static_cast<int32_t>(dt >> 7); // half a turn a second, in Q8 angle units
		int32_t step = static_cast<int32_t>(dt); // 256 map units a second, in Q16
		if ((k & key_select) && (k & (key_l | key_r))) {
			set_view((view + (k & key_r ? 1 : num_views - 1)) % num_views);
			while (keys() & (key_l | key_r)) {
			}
			k &= ~(key_l | key_r);
		}
		if (k & key_select) {
			if (k & key_up)
				pitch8 += turn / 2;
			if (k & key_down)
				pitch8 -= turn / 2;
			if (pitch8 > (200 << 8))
				pitch8 = 200 << 8;
			if (pitch8 < -(200 << 8))
				pitch8 = -(200 << 8);
		} else {
			if (k & key_left)
				yaw8 += turn;
			if (k & key_right)
				yaw8 -= turn;
		}
		cam.yaw = (yaw8 >> 8) & 1023;
		cam.pitch = pitch8 >> 8;
		int32_t cy = sin_q14[cam.yaw + 256], sy = sin_q14[cam.yaw];
		int32_t cp = sin_q14[(cam.pitch & 1023) + 256], sp = sin_q14[cam.pitch & 1023];
		int32_t fwd = 0, side = 0, up = 0;
		if (!(k & key_select)) {
			if (k & key_up)
				fwd += step;
			if (k & key_down)
				fwd -= step;
		}
		if (k & key_r)
			side += step;
		if (k & key_l)
			side -= step;
		if (k & key_a)
			up += step;
		if (k & key_b)
			up -= step;
		// forward = (cy cp, sy cp, sp), right = (sy, -cy, 0)
		cam.pos[0] += static_cast<int32_t>(
		    (static_cast<int64_t>(fwd) * ((cy * cp) >> 14) + static_cast<int64_t>(side) * sy) >> 14);
		cam.pos[1] += static_cast<int32_t>(
		    (static_cast<int64_t>(fwd) * ((sy * cp) >> 14) - static_cast<int64_t>(side) * cy) >> 14);
		cam.pos[2] += static_cast<int32_t>((static_cast<int64_t>(fwd) * sp) >> 14) + up;

		uint32_t t0 = cycles();
		renderer::render(cam, back());
		uint32_t render_cycles = cycles() - t0;
		char * p = hud::cat(line, fps_text(frame_cycles, num));
		p = hud::cat(p, " FPS ");
		hud::cat(p, hud::utoa(render_cycles / 16777, num));
		p = line;
		while (*p)
			p++;
		p = hud::cat(p, "MS ");
		hud::cat(p, views[view].label);
		hud::text(back(), 2, 2, line);
		flip();
		uint32_t now = cycles();
		frame_cycles = now - last;
		last = now;
	}
}
