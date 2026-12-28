// See loop.h and app.h. The flight is flight.h's, timed in microseconds; the walk walk.h's. The
// world ticks at 20 Hz, whatever the frame rate, each tick with the keys held in the frame it falls
// in, so that the same keys tick by tick play out the same on every machine. The frame is drawn
// between the last two ticks: the camera, and the game's things where they were. Everything of the
// machine is platform.h's: the frame and its views, the actions, the clock, the resource pack. On
// the GBA this file's variables are in EWRAM (gba.ld).
#include "loop.h"

#include <string.h>

#include "app.h"
#include "hud.h"
#include "platform.h"
#include "walk.h"
#include "walk_player.h"

namespace loop {
namespace {

const char * banner = nullptr; // the map's name, shown a while on entering it
uint32_t banner_us = 0;
constexpr int max_loaded = 32;
const uint8_t * loaded[max_loaded]; // the sheets read for this map, to free for the next
int num_loaded = 0;

int view_index = 0;
bool fast_cpu = true; // the CPU's clock fast, where the machine has a choice (act_clock toggles)
[[maybe_unused]] bool lit = true; // the maps' lightmaps, where they have them (act_light toggles)
renderer::camera cam;
flight::aim aim_now; // finer than cam's yaw and pitch
// cam and aim_now are the last tick's. The tick before's, to draw between them: the aim, and flying,
// the camera's place (walking, walk.h keeps the player's).
flight::aim aim_before;
int32_t flown_before[3];
uint32_t pressed_unticked; // presses since the last tick, for the next
uint32_t ticks_so_far;
uint32_t (*each_tick)() = nullptr; // each tick's keys, if not the frame's (drive)
uint32_t tick_held_before; // each_tick's keys at the tick before, for presses
// The next camera steps through the map's tour, or with none through all its cameras.
const int * tour = nullptr;
int tour_len = 0;
int tour_pos = 0;
uint32_t last_ticks;
constexpr uint32_t help_for_us = 4000000; // the key help shows this long at the start
uint32_t help_us;
uint32_t held_before; // actions held last frame, for presses
// The last frame's times, for the HUD.
struct frame_info {
	uint32_t frame_us, render_us;
	uint32_t tick_us; // a tick of the world (the last frame's mean)
} info;
uint32_t fps_frames, fps_us, shown_fps10 = 0; // fps averaged over half a second
bool flying_now = false; // walking by default
uint32_t tick_acc_us; // time not yet ticked

using namespace platform;

// Looking up and down, and turning, for dt_us.
void look(uint32_t k, uint32_t dt_us) {
	const int32_t turn = flight::turn_for<1000000>(dt_us);
	if (k & (act_look_up | act_look_down))
		aim_now.tilt(flight::axis(k & act_look_up, k & act_look_down), turn);
	aim_now.turn(flight::axis(k & act_turn_left, k & act_turn_right), turn);
	aim_now.onto(cam);
}

int forward_of(uint32_t k) { return flight::axis(k & act_forward, k & act_back); }
int side_of(uint32_t k) { return flight::axis(k & act_strafe_right, k & act_strafe_left); }

void fly(uint32_t k, uint32_t dt_us) {
	flight::fly(cam, flight::step_for<1000000>(dt_us), forward_of(k), side_of(k), flight::axis(k & act_rise, k & act_sink));
}

// The last tick's place and aim are the tick before's too: nothing to draw between, after a jump.
void settle() {
	aim_before = aim_now;
	memcpy(flown_before, cam.pos, sizeof flown_before);
}

void draw_hud(renderer::pixel * fb) {
	char line[16], num[16];
	hud::cat(hud::cat(line, hud::tenths(shown_fps10, num)), " FPS"); // the only line at the top
#ifdef RENDER_DEPTH
	// The text is marked nearest in the depth buffer, so the sprites drawn later stay behind it.
	uint16_t * const over = renderer::zbuf;
#else
	uint16_t * const over = nullptr;
#endif
	int top = 2; // the next line's row
	hud::text(fb, 2, top, line, hud::white, over);
	top += 12;
	// What is being said, at the bottom, above the key help while it shows, below the lines above.
	int help_lines = 0;
	while (help_lines < 4 && help(help_lines, flying_now))
		help_lines++;
	const int help_y = renderer::view_rows() - 12 * help_lines; // the key help, at the bottom
	const int last = help_us ? help_y - 14 : renderer::view_rows() - 14;
	caption::rows said;
	const int rows = app::caption(said, (last - top) / 12 + 1);
	const int first_y = last - (rows - 1) * 12;
	for (int i = 0; i < rows; i++)
		hud::text(fb, (hud::columns - static_cast<int>(strlen(said[i])) * 4) / 2, first_y + 12 * i, said[i],
		    hud::white, over);
	if (banner_us && banner) {
		// A third of the way down, or higher in a short view (the GBA's half rows), clear of the help;
		// not over a caption.
		const int y = renderer::view_rows() / 3 < help_y - 12 ? renderer::view_rows() / 3 : help_y - 12;
		if (!rows || y + 12 <= first_y)
			hud::text(fb, (hud::columns - static_cast<int>(strlen(banner)) * 4) / 2, y, banner, hud::white, over);
	}
	if (help_us)
		for (int i = 0; i < help_lines; i++)
			hud::text(fb, 2, help_y + 12 * i, help(i, flying_now), hud::white, over);
}

// Walking from where the camera is; from the player start if the player doesn't fit there.
void land() {
	if (!walk::place_eye(cam.pos)) {
		int yaw;
		walk::start_pose(cam.pos, yaw);
		walk::place_eye(cam.pos);
		aim_now = flight::aim { yaw << 8, 0 };
		aim_now.onto(cam);
	}
	walk::eye_between(1 << 16, cam.pos);
	settle();
}

void set_flying(bool f) {
	flying_now = f;
	if (!flying_now)
		land();
	else
		walk::park(); // nobody bumps into a player who isn't there
	settle();
}

// The next camera: the tour's, or the map's cameras in turn.
void next_camera() {
	tour_pos++;
	jump_to(tour ? tour[tour_pos % tour_len] : tour_pos % renderer::num_cameras());
}

// One tick of the world, with keys k held and pressed: flying or walking, the player's attack,
// look and move, then the game's things.
void tick(uint32_t k, uint32_t pressed) {
	aim_before = aim_now;
	memcpy(flown_before, cam.pos, sizeof flown_before);
	if (pressed & act_fly)
		set_flying(!flying_now);
	if ((pressed & act_attack) && !flying_now)
		app::attack();
	look(k, walk::tick_us);
	if (flying_now) {
		fly(k, walk::tick_us);
	} else {
		walk::tick(cam.yaw, forward_of(k), side_of(k), (k & act_rise) != 0, !(k & act_walk));
		walk::eye_between(1 << 16, cam.pos);
	}
	app::tick();
}

} // namespace

void start() {
	view_index = 0;
	fast_clock(fast_cpu);
}

void started() { last_ticks = ticks(); }

void show_help() { help_us = help_for_us; }

bool load(const level & l) {
	uint32_t tex_size = 0;
	uint8_t * tex = texture_ram(tex_size);
	return renderer::init(l.map, tex, tex_size) && walk::init(l.map, l.hulls);
}

void begin(const char * name, const int * cameras, int n) {
	set_palette(renderer::palette());
	set_view(view_index); // renderer::init sets its own
	tour = cameras;
	tour_len = n;
	tour_pos = -1; // the next camera is then the first
	flying_now = false;
	jump_to(0); // the player start
	banner = name;
	banner_us = 2000000;
}

sheets load_sheets(bool (*wanted)(const char * name)) {
	sprites::clear();
	for (int i = 0; i < num_loaded; i++)
		free_resource(loaded[i]);
	num_loaded = 0;
	int n;
	const resources::entry * e = resources::entries(resource_index(), n);
	if (!e)
		return sheets::no_pack;
	int want = 0, added = 0;
	for (int i = 0; i < n; i++)
		if (e[i].kind == resources::kind_sprites && wanted(e[i].name)) {
			want++;
			if (const uint8_t * blob = num_loaded < max_loaded ? load_resource(e[i]) : nullptr) {
				loaded[num_loaded++] = blob;
				added += sprites::add(blob);
			}
		}
	return added < want ? sheets::some : sheets::all;
}

uint32_t ticks_run() { return ticks_so_far; }

void drive(uint32_t (*keys)()) { each_tick = keys; }

const renderer::camera & camera() { return cam; }
const flight::aim & aim() { return aim_now; }
bool flying() { return flying_now; }

void player(int32_t pos[3]) {
	if (flying_now)
		memcpy(pos, cam.pos, sizeof cam.pos);
	else
		walk::origin(pos);
}

void set_view(int v) {
	view_index = v;
#ifdef RENDER_WIDE
	renderer::set_view(view_of(v).rows, view_of(v).focal, view_of(v).columns);
#else
	renderer::set_view(view_of(v).rows, view_of(v).focal);
#endif
	show_view(v);
}

void place(const int32_t eye[3], int yaw) {
	memcpy(cam.pos, eye, sizeof cam.pos);
	aim_now = flight::aim { (yaw & 1023) << 8, 0 };
	aim_now.onto(cam);
	if (!flying_now)
		land();
	settle();
}

void jump_to(int i) {
	cam = renderer::get_camera(i % renderer::num_cameras());
	aim_now = flight::aim::of(cam);
	if (!flying_now)
		land();
	settle();
}

bool frame() {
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

	const uint32_t k = actions();
	const uint32_t pressed = k & ~held_before;
	held_before = k;
	if (k & act_quit)
		return false;
	if (!app::screen()) { // the frame's own keys: the view, the camera, the clock, the light
		const int views = num_views();
		for (int v = 0; v < views && v < 4; v++)
			if (pressed & (act_view_0 << v))
				set_view(v);
		if (pressed & act_view_next)
			set_view((view_index + 1) % views);
		if (pressed & act_view_prev)
			set_view((view_index + views - 1) % views);
		if (pressed & act_next_camera)
			next_camera();
		if (pressed & act_clock)
			fast_clock(fast_cpu = !fast_cpu);
#ifdef RENDER_LIGHT
		if (pressed & act_light)
			renderer::set_lighting(lit = !lit);
#endif
	}
	pressed_unticked |= pressed;
	// The ticks due since the last frame, three at most (past that the game slows rather than the
	// frame), each with the frame's keys or each_tick's. A screen ticks too, the game standing
	// still behind it.
	tick_acc_us += info.frame_us < 250000 ? info.frame_us : 250000;
	const uint32_t t0 = ticks();
	int ran = 0;
	while (tick_acc_us >= walk::tick_us) {
		if (ran == 3) {
			tick_acc_us %= walk::tick_us;
			break;
		}
		tick_acc_us -= walk::tick_us;
		ran++;
		uint32_t tk = k, tp = pressed_unticked;
		pressed_unticked = 0;
		if (each_tick) {
			tk = each_tick();
			tp = tk & ~tick_held_before;
			tick_held_before = tk;
			if (tk & act_quit)
				return false;
		}
		ticks_so_far++;
		if (app::screen())
			app::screen_tick(tp);
		else
			tick(tk, tp);
		app::ticked();
	}
	if (ran)
		info.tick_us = ticks_to_us(ticks() - t0) / ran;
	if (app::screen()) {
		app::screen_frame(tick_acc_us);
		return true;
	}

	// The camera between the last two ticks.
	const int32_t a = walk_player::fraction_of(tick_acc_us, walk::tick_us);
	renderer::camera view = cam;
	const flight::aim between { aim_before.yaw8 + static_cast<int32_t>((int64_t(aim_now.yaw8) - aim_before.yaw8) * a >> 16),
		                        aim_before.pitch8 + static_cast<int32_t>((int64_t(aim_now.pitch8) - aim_before.pitch8) * a >> 16) };
	between.onto(view);
	if (flying_now)
		for (int i = 0; i < 3; i++)
			view.pos[i] = flown_before[i] + static_cast<int32_t>((int64_t(cam.pos[i]) - flown_before[i]) * a >> 16);
	else
		walk::eye_between(a, view.pos);

	renderer::pixel * const fb = platform::frame();
	int shown;
	const sprites::item * const items = app::sprites(view.pos, a, shown);
	sprites_ahead(items, shown);
	uint32_t t0r = ticks();
	renderer::render(view, fb);
	info.render_us = ticks_to_us(ticks() - t0r);
	frame_drawn();
	draw_hud(fb);
	present();
	return true;
}

} // namespace loop
