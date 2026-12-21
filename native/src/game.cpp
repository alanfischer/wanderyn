// See game.h. The flight is native/src/flight.h's, timed in microseconds. The walk is the shared
// player (walk_player.h), through walk.h: the player ticks at 20 Hz and the camera is drawn between
// the last two ticks. Everything of the machine is platform.h's: the frame and its views, the
// actions, the clock, the resource pack. On the GBA this file's variables are in EWRAM (gba.ld).
#include "game.h"

#include <string.h>

#include "cast.h"
#include "flight.h"
#include "hud.h"
#include "platform.h"
#include "render.h"
#include "sprites.h"
#include "story.h"
#include "walk.h"
#include "walk_player.h"

namespace game {
namespace {

level levels[num_levels];
int level_now = island;
// The story (story.h), the game's own: on the island Bob, Jeff and Fred (the cast, cast.h) talk
// to the player and walk its points, and at the map's cellar it takes the player into the
// cathedral. It sees the player (walking, the player's origin; flying, the camera) and the cast.
story::machine<int32_t> tale(story::map_space, story::FIRST_STEP);
story::facts<int32_t> seen;
cast::troupe troupe;
sprites::item shown[cast::troupe::max_visible]; // this frame's sprites, for sprites_ahead()
const char * banner = nullptr; // the map's name, shown a while on entering it
const char * sprites_missing = nullptr; // why there are no sprites, if there aren't
uint32_t sprite_bytes = 0; // the resource pack's sprites
char memory_line[40]; // "SPRITES 364K RAM FREE 52K", under the island's banner
uint32_t banner_us = 0;

int view_index = 0;
renderer::camera cam;
flight::aim aim; // finer than cam's yaw and pitch
// In the cathedral, the next camera steps through these of its cameras (its busiest views), then
// the rest.
constexpr int tour[] = { 28, 44, 10, 63, 5, 57, 2 };
constexpr int tour_len = sizeof tour / sizeof tour[0];
int tour_pos = 0;
uint32_t last_ticks;
uint32_t help_us = 4000000; // the key help shows this long at the start
uint32_t held_before; // actions held last frame, for presses
// The last frame's times, for the HUD.
struct frame_info {
	uint32_t frame_us, render_us;
	uint32_t tick_us; // the player's tick, walking (the last frame's mean)
} info;
uint32_t fps_frames, fps_us, shown_fps10 = 0; // fps averaged over half a second
bool flying = false; // walking by default
uint32_t tick_acc_us; // time not yet ticked

using namespace platform;

// Looking up and down, and turning. dt_us here and below is the frame's time, at most a quarter
// second.
void look(uint32_t k, uint32_t dt_us) {
	const int32_t turn = flight::turn_for<1000000>(dt_us);
	if (k & (act_look_up | act_look_down))
		aim.tilt(flight::axis(k & act_look_up, k & act_look_down), turn);
	aim.turn(flight::axis(k & act_turn_left, k & act_turn_right), turn);
	aim.onto(cam);
}

int forward_of(uint32_t k) { return flight::axis(k & act_forward, k & act_back); }
int side_of(uint32_t k) { return flight::axis(k & act_strafe_right, k & act_strafe_left); }

void fly(uint32_t k, uint32_t dt_us) {
	flight::fly(cam, flight::step_for<1000000>(dt_us), forward_of(k), side_of(k), flight::axis(k & act_rise, k & act_sink));
}

// Walking: the player's ticks due since the last frame (three at most), then the camera between
// the last two.
void walk_frame(uint32_t k, uint32_t dt_us) {
	tick_acc_us += dt_us;
	const int forward = forward_of(k), side = side_of(k);
	const uint32_t t0 = ticks();
	const int ran = walk_player::run_due(tick_acc_us, walk::tick_us, 3,
	    [&] { walk::tick(cam.yaw, forward, side, (k & act_rise) != 0, !(k & act_walk)); });
	if (ran)
		info.tick_us = ticks_to_us(ticks() - t0) / ran;
	walk::eye_between(walk_player::fraction_of(tick_acc_us, walk::tick_us), cam.pos);
}

// "0.8"
char * ms_text(uint32_t us, char * out) { return hud::tenths((us + 50) / 100, out); }

void draw_hud(uint16_t * fb) {
	char line[64], num[16];
	char * p = hud::cat(line, hud::tenths(shown_fps10, num));
	p = hud::cat(p, " FPS R");
	p = hud::cat(p, hud::utoa((info.render_us + 500) / 1000, num));
	if (!flying) {
		p = hud::cat(p, " T");
		p = hud::cat(p, ms_text(info.tick_us, num));
	}
	p = hud::cat(p, "MS ");
	p = hud::cat(p, view_of(view_index).label);
	hud::cat(p, flying ? " FLY" : " WALK");
#ifdef RENDER_DEPTH
	// The text is marked nearest in the depth buffer, so the sprites drawn later stay behind it.
	uint16_t * const over = renderer::zbuf;
#else
	uint16_t * const over = nullptr;
#endif
	hud::text(fb, 2, 2, line, hud::white, over);
	// What the soldiers say, at the bottom, above the key help while it shows, below the top line.
	const int help_y = renderer::view_rows() - 36; // the key help's three lines, at the bottom
	const int last = help_us ? help_y - 14 : renderer::view_rows() - 14;
	char said[cast::troupe::caption_rows][cast::troupe::caption_cols + 1];
	const int rows = troupe.caption(said, (last - 14) / 12 + 1);
	const int first_y = last - (rows - 1) * 12;
	for (int i = 0; i < rows; i++)
		hud::text(fb, (renderer::width - static_cast<int>(strlen(said[i])) * 4) / 2, first_y + 12 * i, said[i],
		    hud::white, over);
	if (banner_us && banner) {
		// A third of the way down, or higher in a short view (the GBA's half rows), clear of the help;
		// not over a caption.
		const int y = renderer::view_rows() / 3 < help_y - 24 ? renderer::view_rows() / 3 : help_y - 24;
		const bool memory = level_now == island; // how much the sprites took, and what is left
		if (!rows || y + (memory ? 24 : 12) <= first_y) {
			hud::text(fb, (renderer::width - static_cast<int>(strlen(banner)) * 4) / 2, y, banner, hud::white, over);
			if (memory)
				hud::text(fb, (renderer::width - static_cast<int>(strlen(memory_line)) * 4) / 2, y + 12, memory_line,
				    hud::white, over);
		}
	}
	if (help_us) {
		const int y = help_y;
		for (int i = 0; i < 3; i++)
			if (const char * h = help(i, flying))
				hud::text(fb, 2, y + 12 * i, h, hud::white, over);
	}
}

// Walking from where the camera is; from the player start if the player doesn't fit there.
void land() {
	if (!walk::place_eye(cam.pos)) {
		int yaw;
		walk::start_pose(cam.pos, yaw);
		walk::place_eye(cam.pos);
		aim = flight::aim { yaw << 8, 0 };
		aim.onto(cam);
	}
	tick_acc_us = 0;
}

void set_flying(bool f) {
	flying = f;
	if (!flying)
		land();
}

// The map's story points, for the story to see.
void see_points(const uint8_t * blob) {
	seen = story::facts<int32_t> {};
	int n;
	const map::story_point * sp = map::story_points(blob, n);
	for (int i = 0; i < n; i++) {
		const story::Point p = story::point_of(sp[i].name, sp[i].number);
		if (p != story::no_point) {
			memcpy(seen.at[p], sp[i].pos, sizeof seen.at[p]);
			seen.has[p] = true;
		}
	}
	seen.present[story::PLAYER] = true;
}

// dt_us of the cast, then one think of the story with the player where it is now and the cast
// doing what it says: true when it goes into the cathedral.
bool tell_story(uint32_t dt_us) {
	if (flying)
		memcpy(seen.pos[story::PLAYER], cam.pos, sizeof cam.pos);
	else
		walk::origin(seen.pos[story::PLAYER]);
	troupe.step(dt_us / 1000, seen);
	troupe.report(seen);
	story::command said[8];
	const int n = tale.think(seen, said, 8);
	bool cathedral = false;
	for (int i = 0; i < n; i++) {
		if (said[i].what == story::act::load_level_2)
			cathedral = true;
		troupe.obey(said[i]);
		troupe.see(said[i]);
	}
	return cathedral;
}

// The next camera: the cathedral's tour, then (and elsewhere) the map's cameras in turn.
void next_camera() {
	tour_pos++;
	int n = renderer::num_cameras();
	jump_to(level_now == cathedral && n > 63 ? tour[tour_pos % tour_len] : tour_pos % n);
}

// Every sprite sheet in the resource pack. Null, or why there are none or not all.
const char * load_sprites() {
	const uint8_t * index = resource_index();
	int n;
	const resources::entry * e = resources::entries(index, n);
	if (!e)
		return "NO SPRITES: SOLDIERS UNSEEN";
	int wanted = 0, added = 0;
	for (int i = 0; i < n; i++)
		if (e[i].kind == resources::kind_sprites) {
			wanted++;
			if (const uint8_t * blob = load_resource(e[i])) {
				added += sprites::add(blob);
				sprite_bytes += e[i].size;
			}
		}
	return added < wanted ? "SPRITES DID NOT ALL LOAD" : nullptr;
}

} // namespace

bool init(const level & island_level, const level & cathedral_level) {
	sprites_missing = load_sprites();
	char num[12];
	char * p = hud::cat(memory_line, "SPRITES ");
	p = hud::cat(p, hud::utoa((sprite_bytes + 512) / 1024, num));
	p = hud::cat(p, "K");
	if (const uint32_t left = free_ram(); left != UINT32_MAX) {
		p = hud::cat(p, " RAM FREE ");
		p = hud::cat(p, hud::utoa(left / 1024, num));
		hud::cat(p, "K");
	}
	levels[island] = island_level;
	levels[cathedral] = cathedral_level;
	view_index = 0;
	if (!enter(island))
		return false;
	help_us = 4000000;
	last_ticks = ticks();
	return true;
}

bool enter(int l) {
	uint32_t tex_size = 0;
	uint8_t * tex = texture_ram(tex_size);
	if (!renderer::init(levels[l].map, tex, tex_size) || !walk::init(levels[l].map, levels[l].hulls))
		return false;
	level_now = l;
	see_points(levels[l].map);
	troupe.enter(levels[l].map);
#ifdef RENDER_DEPTH
	renderer::keep_depth(troupe.has_sprites()); // the cathedral's props, behind its walls
#endif
	if (l == island)
		tale.set_step(story::FIRST_STEP);
	set_palette(renderer::palette());
	set_view(view_index); // renderer::init sets its own
	tour_pos = -1; // the next camera then tours the map's cameras
	flying = false;
	jump_to(0); // the player start, as in the game: on the island, the lifeboat at its south tip
	banner = l == island ? (sprites_missing ? sprites_missing : "THE ISLAND") : "THE CATHEDRAL";
	banner_us = 2000000;
	return true;
}

int current_level() { return level_now; }

int story_step() { return tale.get_step(); }

void set_view(int v) {
	view_index = v;
	renderer::set_view(view_of(v).rows, view_of(v).focal);
	show_view(v);
}

void place(const int32_t eye[3], int yaw) {
	memcpy(cam.pos, eye, sizeof cam.pos);
	aim = flight::aim { (yaw & 1023) << 8, 0 };
	aim.onto(cam);
	if (!flying)
		land();
}

void jump_to(int i) {
	cam = renderer::get_camera(i % renderer::num_cameras());
	aim = flight::aim::of(cam);
	if (!flying)
		land();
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
	const int views = num_views();
	for (int v = 0; v < views && v < 4; v++)
		if (pressed & (act_view_0 << v))
			set_view(v);
	if (pressed & act_view_next)
		set_view((view_index + 1) % views);
	if (pressed & act_view_prev)
		set_view((view_index + views - 1) % views);
	if (pressed & act_fly)
		set_flying(!flying);
	if (pressed & act_next_camera)
		next_camera();
	const uint32_t dt_us = info.frame_us < 250000 ? info.frame_us : 250000; // a stall moves a quarter second
	look(k, dt_us);
	if (flying)
		fly(k, dt_us);
	else
		walk_frame(k, dt_us);
	if (tell_story(dt_us))
		enter(cathedral); // into the cathedral, as the game does

	uint16_t * const fb = platform::frame();
	sprites_ahead(shown, troupe.visible(cam.pos, shown));
	uint32_t t0 = ticks();
	renderer::render(cam, fb);
	info.render_us = ticks_to_us(ticks() - t0);
	frame_drawn();
	draw_hud(fb);
	present();
	return true;
}

} // namespace game
