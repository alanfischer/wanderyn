// See demo.h. The flight is the GBA ROM's (gba/src/main_gba.cpp), timed in microseconds
// rather than GBA cycles: half a turn a second, 256 map units a second. The walk is the GBA walk's
// (gba/src/walk_main.cpp), through walk.h: the player ticks at 20 Hz and the camera is drawn
// between the last two ticks.
#include "demo.h"

#include <string.h>

#include "hud.h"
#include "platform.h"
#include "render.h"
#include "tables.h"
#include "walk.h"

namespace demo {
namespace {

using platform::screen_h;
using platform::screen_w;

// The renderer's frame: renderer::width x max_rows cells, each a palette index twice.
uint16_t fb[renderer::width * renderer::max_rows];
uint16_t rgb[256]; // the map's palette as RGB565

level levels[num_levels];
int level_now = island;
// The island's way into the cathedral: island.map's wanderyn_story "LoadLevel2". The game loads
// the cathedral when the player comes within 2 m (exit_reach) of it (story_manager.gd).
constexpr int32_t exit_units[3] = { 992, 3144, -176 };
const char * banner = nullptr; // the map's name, shown a while on entering it
uint32_t banner_us = 0;

int view_index = 0;
renderer::camera cam;
int32_t yaw8, pitch8; // Q8 angles, 1024 to a turn
// In the cathedral, EXE steps through these benchmark cameras (its busiest views), then the rest.
constexpr int tour[] = { 28, 44, 10, 63, 5, 57, 2 };
constexpr int tour_len = sizeof tour / sizeof tour[0];
int tour_pos = 0;
void next_camera();
uint32_t last_ticks;
uint32_t help_us = 4000000; // the key help shows this long at the start
uint32_t held_before; // keys held last frame, for presses
frame_info info;
uint32_t fps_frames, fps_us, shown_fps10 = 0; // fps averaged over half a second
bool flying = false; // walking by default; F4 toggles
uint32_t tick_acc_us; // time not yet ticked

// The map's BGR555 (the GBA's) to RGB565.
uint16_t to_rgb565(uint16_t c) {
	uint32_t r = c & 31, g = (c >> 5) & 31, b = (c >> 10) & 31;
	return static_cast<uint16_t>(r << 11 | g << 6 | (g >> 4) << 5 | b);
}

struct placement {
	int x0, y0, w, h;
};
placement place(const view & v) {
	int w = renderer::width * v.xscale, h = v.rows * v.yscale2 / 2;
	return placement { (screen_w - w) / 2, (screen_h - h) / 2, w, h };
}

void fill(uint16_t * p, int n, uint16_t c) {
	for (; n > 0; n--)
		*p++ = c;
}

// The renderer's frame onto the screen, scaled; black around it. The border is redrawn every
// frame because the platform may flip between VRAMs.
void blit(uint16_t * vram) {
	const view & v = views[view_index];
	const placement p = place(v);
	fill(vram, p.y0 * screen_w, 0);
	fill(vram + (p.y0 + p.h) * screen_w, (screen_h - p.y0 - p.h) * screen_w, 0);
	int prev = -1;
	for (int dy = 0; dy < p.h; dy++) {
		uint16_t * row = vram + (p.y0 + dy) * screen_w;
		fill(row, p.x0, 0);
		fill(row + p.x0 + p.w, screen_w - p.x0 - p.w, 0);
		uint16_t * out = row + p.x0;
		int sr = dy * 2 / v.yscale2;
		if (sr == prev) { // the same source row again: copy the one just drawn
			memcpy(out, out - screen_w, p.w * sizeof(uint16_t));
			continue;
		}
		prev = sr;
		const uint16_t * in = fb + sr * renderer::width;
		if (v.xscale == 3)
			for (int x = 0; x < renderer::width; x++, out += 3) {
				uint16_t c = rgb[in[x] & 0xFF];
				out[0] = c;
				out[1] = c;
				out[2] = c;
			}
		else
			for (int x = 0; x < renderer::width; x++, out += 2) {
				uint16_t c = rgb[in[x] & 0xFF];
				out[0] = c;
				out[1] = c;
			}
	}
}

// "23.4"
char * fps_text(uint32_t tenths, char * out) {
	char * p = hud::utoa(tenths / 10, out);
	while (*p)
		p++;
	*p++ = '.';
	*p++ = static_cast<char>('0' + tenths % 10);
	*p = 0;
	return out;
}

// Turning and looking, in either mode: half a turn a second in Q8 angle units (512 << 8 a
// second).
void look(uint32_t k, uint32_t dt_us) {
	if (dt_us > 250000)
		dt_us = 250000;
	int32_t turn = static_cast<int32_t>((static_cast<uint64_t>(dt_us) * (512 << 8)) / 1000000);
	using namespace platform;
	if (k & key_shift) {
		if (k & key_up)
			pitch8 += turn / 2;
		if (k & key_down)
			pitch8 -= turn / 2;
		if (pitch8 > (200 << 8))
			pitch8 = 200 << 8;
		if (pitch8 < -(200 << 8))
			pitch8 = -(200 << 8);
	}
	if (k & key_left)
		yaw8 += turn;
	if (k & key_right)
		yaw8 -= turn;
	cam.yaw = (yaw8 >> 8) & 1023;
	cam.pitch = pitch8 >> 8;
}

// Flying: 256 map units a second in Q16, through walls.
void fly(uint32_t k, uint32_t dt_us) {
	if (dt_us > 250000)
		dt_us = 250000;
	int32_t step = static_cast<int32_t>((static_cast<uint64_t>(dt_us) * (256 << 16)) / 1000000);
	using namespace platform;
	int32_t cy = sin_q14[cam.yaw + 256], sy = sin_q14[cam.yaw];
	int32_t cp = sin_q14[(cam.pitch & 1023) + 256], sp = sin_q14[cam.pitch & 1023];
	int32_t fwd = 0, side = 0, up = 0;
	if (!(k & key_shift)) {
		if (k & key_up)
			fwd += step;
		if (k & key_down)
			fwd -= step;
	}
	if (k & key_strafe_r)
		side += step;
	if (k & key_strafe_l)
		side -= step;
	if (k & key_rise)
		up += step;
	if (k & key_sink)
		up -= step;
	// forward = (cy cp, sy cp, sp), right = (sy, -cy, 0)
	cam.pos[0] += static_cast<int32_t>(
	    (static_cast<int64_t>(fwd) * ((cy * cp) >> 14) + static_cast<int64_t>(side) * sy) >> 14);
	cam.pos[1] += static_cast<int32_t>(
	    (static_cast<int64_t>(fwd) * ((sy * cp) >> 14) - static_cast<int64_t>(side) * cy) >> 14);
	cam.pos[2] += static_cast<int32_t>((static_cast<int64_t>(fwd) * sp) >> 14) + up;
}

// Walking: the player's ticks due since the last frame (three at most; past that the game slows
// rather than the frame), then the camera between the last two.
void walk_frame(uint32_t k, uint32_t dt_us) {
	using namespace platform;
	tick_acc_us += dt_us > 250000 ? 250000 : dt_us;
	const int forward = (k & key_shift) ? 0 : ((k & key_up) ? 1 : 0) - ((k & key_down) ? 1 : 0);
	const int side = ((k & key_strafe_r) ? 1 : 0) - ((k & key_strafe_l) ? 1 : 0);
	const uint32_t t0 = ticks();
	int ran = 0, traces = 0;
	while (tick_acc_us >= walk::tick_us) {
		if (ran == 3) {
			tick_acc_us %= walk::tick_us;
			break;
		}
		traces += walk::tick(cam.yaw, forward, side, (k & key_rise) != 0, !(k & key_walk));
		tick_acc_us -= walk::tick_us;
		++ran;
	}
	if (ran) {
		info.tick_us = ticks_to_us(ticks() - t0) / ran;
		info.traces = traces / ran;
	}
	const int32_t a = static_cast<int32_t>((static_cast<uint64_t>(tick_acc_us) << 16) / walk::tick_us);
	walk::eye_between(a, cam.pos);
}

// "0.8"
char * ms_text(uint32_t us, char * out) { return fps_text((us + 50) / 100, out); }

void draw_hud() {
	char line[64], num[16];
	char * p = hud::cat(line, fps_text(shown_fps10, num));
	p = hud::cat(p, " FPS R");
	p = hud::cat(p, hud::utoa((info.render_us + 500) / 1000, num));
	if (!flying) {
		p = hud::cat(p, " T");
		p = hud::cat(p, ms_text(info.tick_us, num));
	}
	p = hud::cat(p, "MS ");
	p = hud::cat(p, views[view_index].label);
	hud::cat(p, flying ? " FLY" : " WALK");
	hud::text(fb, 2, 2, line);
	if (banner_us && banner) {
		int n = 0;
		while (banner[n])
			n++;
		hud::text(fb, (renderer::width - n * 4) / 2, renderer::view_rows() / 3, banner);
	}
	if (help_us) {
		int y = renderer::view_rows() - 36;
		hud::text(fb, 2, y, "ARROWS MOVE  SHIFT LOOK");
		hud::text(fb, 2, y + 12, flying ? "4 6 STRAFE  8 2 UP DOWN" : "4 6 STRAFE 8 JUMP ALPHA WALK");
		hud::text(fb, 2, y + 24, flying ? "F4 WALK F1-F3 VIEW EXE NEXT" : "F4 FLY F1-F3 VIEW EXE NEXT");
	}
}

// Walking from where the camera is; from the player start if the player doesn't fit there.
void land() {
	if (!walk::place_eye(cam.pos)) {
		int yaw;
		walk::start_pose(cam.pos, yaw);
		walk::place_eye(cam.pos);
		yaw8 = yaw << 8;
		pitch8 = 0;
		cam.yaw = yaw & 1023;
		cam.pitch = 0;
	}
	tick_acc_us = 0;
}

void set_flying(bool f) {
	flying = f;
	if (!flying)
		land();
}

// Within exit_reach of the island's way into the cathedral: the player walking, the camera flying.
bool at_exit() {
	int32_t o[3], e[3];
	if (flying)
		memcpy(o, cam.pos, sizeof o);
	else
		walk::origin(o);
	exit_point(e);
	int64_t d2 = 0;
	for (int i = 0; i < 3; i++) {
		const int64_t d = (o[i] - e[i]) >> 8; // Q8, so the squares stay in range
		d2 += d * d;
	}
	return d2 < static_cast<int64_t>(exit_reach << 8) * (exit_reach << 8);
}

} // namespace

bool init(const level & island_level, const level & cathedral_level) {
	levels[island] = island_level;
	levels[cathedral] = cathedral_level;
	view_index = 0;
	if (!enter(island))
		return false;
	help_us = 4000000;
	last_ticks = platform::ticks();
	return true;
}

bool enter(int l) {
	if (!renderer::init(levels[l].map) || !walk::init(levels[l].map, levels[l].hulls))
		return false;
	level_now = l;
	const uint16_t * pal = renderer::palette();
	for (int i = 0; i < 256; i++)
		rgb[i] = to_rgb565(pal[i]);
	set_view(view_index); // renderer::init sets its own
	tour_pos = -1; // EXE then tours the map's cameras
	flying = false;
	jump_to(0); // the player start, as in the game: on the island, the lifeboat at its south tip
	banner = l == island ? "THE ISLAND" : "THE CATHEDRAL";
	banner_us = 2000000;
	return true;
}

int current_level() { return level_now; }

void exit_point(int32_t p[3]) {
	for (int i = 0; i < 3; i++)
		p[i] = exit_units[i] << 16;
}

void set_view(int v) {
	view_index = v;
	renderer::set_view(views[v].rows, views[v].focal);
}

int current_view() { return view_index; }

void place(const int32_t eye[3], int yaw) {
	memcpy(cam.pos, eye, sizeof cam.pos);
	cam.yaw = yaw & 1023;
	cam.pitch = 0;
	yaw8 = cam.yaw << 8;
	pitch8 = 0;
	if (!flying)
		land();
}

void jump_to(int i) {
	cam = renderer::get_camera(i % renderer::num_cameras());
	yaw8 = cam.yaw << 8;
	pitch8 = cam.pitch << 8;
	if (!flying)
		land();
}

namespace {
// The next camera: the cathedral's tour, then (and elsewhere) the map's cameras in turn.
void next_camera() {
	tour_pos++;
	int n = renderer::num_cameras();
	jump_to(level_now == cathedral && n > 63 ? tour[tour_pos % tour_len] : tour_pos % n);
}
} // namespace

frame_info last_frame() { return info; }

bool frame() {
	using namespace platform;
	uint32_t now = ticks();
	info.frame_us = ticks_to_us(now - last_ticks);
	last_ticks = now;
	fps_frames++;
	fps_us += info.frame_us;
	if (fps_us >= 500000) {
		shown_fps10 = static_cast<uint32_t>((static_cast<uint64_t>(fps_frames) * 10000000 + fps_us / 2) / fps_us);
		fps_frames = fps_us = 0;
	}
	help_us = help_us > info.frame_us ? help_us - info.frame_us : 0;
	banner_us = banner_us > info.frame_us ? banner_us - info.frame_us : 0;

	uint32_t k = keys();
	uint32_t pressed = k & ~held_before;
	held_before = k;
	if (k & key_exit)
		return false;
	if (pressed & key_view1)
		set_view(0);
	if (pressed & key_view2)
		set_view(1);
	if (pressed & key_view3)
		set_view(2);
	if (pressed & key_mode)
		set_flying(!flying);
	if (pressed & key_next)
		next_camera();
	look(k, info.frame_us);
	if (flying)
		fly(k, info.frame_us);
	else
		walk_frame(k, info.frame_us);
	if (level_now == island && at_exit())
		enter(cathedral); // into the cathedral, as the game does

	uint32_t t0 = ticks();
	renderer::render(cam, fb);
	uint32_t t1 = ticks();
	draw_hud();
	blit(vram());
	uint32_t t2 = ticks();
	info.render_us = ticks_to_us(t1 - t0);
	info.blit_us = ticks_to_us(t2 - t1);
	present();
	return true;
}

} // namespace demo
