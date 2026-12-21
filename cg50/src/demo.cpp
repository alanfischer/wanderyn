// See demo.h. The flight is the one the GBA ROM flies (native/src/flight.h), timed in microseconds
// rather than GBA cycles. The walk is the shared player (native/src/walk_player.h), through walk.h:
// the player ticks at 20 Hz and the camera is drawn between the last two ticks.
#include "demo.h"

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

namespace demo {
namespace {

using platform::screen_h;
using platform::screen_w;

// The renderer's frame: the view's columns by its rows, a palette index a pixel.
renderer::pixel fb[renderer::max_cells];
uint32_t rgb2[256]; // the map's palette as RGB565, each colour twice: two pixels in one store

level levels[num_levels];
int level_now = island;
// The story (native/src/story.h), the game's own: on the island Bob, Jeff and Fred (the cast,
// native/src/cast.h) talk to the player and walk its points, and at the map's cellar it takes
// the player into the cathedral. It sees the player (walking, the player's origin; flying, the
// camera) and the cast.
story::machine<int32_t> tale(story::map_space, story::FIRST_STEP);
story::facts<int32_t> seen;
cast::troupe troupe;
const char * banner = nullptr; // the map's name, shown a while on entering it
const char * sprites_missing = nullptr; // why there are no sprites, if there aren't
uint32_t sprite_bytes = 0; // read into RAM from the resource pack, for this map
char memory_line[40]; // "SPRITES 364K RAM FREE 52K", under the map's banner
constexpr int max_loaded = 32;
const uint8_t * loaded[max_loaded]; // the sheets read for this map, to free for the next
int num_loaded = 0;
uint32_t banner_us = 0;

int view_index = sharp_view;
bool fast_cpu = true; // the CPU's clock fast (F6 toggles)
bool lit = true; // the maps' lightmaps (OPTN toggles)
renderer::camera cam;
flight::aim aim; // finer than cam's yaw and pitch
// In the cathedral, EXE steps through these benchmark cameras (its busiest views), then the rest.
constexpr int tour[] = { 28, 44, 10, 63, 5, 57, 2 };
constexpr int tour_len = sizeof tour / sizeof tour[0];
int tour_pos = 0;
uint32_t last_ticks;
uint32_t help_us = 4000000; // the key help shows this long at the start
uint32_t held_before; // keys held last frame, for presses
// The last frame's times, for the HUD.
struct frame_info {
	uint32_t frame_us, render_us;
	uint32_t tick_us; // the player's tick, walking (the last frame's mean)
} info;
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
constexpr bool even_edges() {
	for (const view & v : views)
		if ((platform::screen_w - v.columns * v.xscale2 / 2) / 2 % 2 || v.columns % 4)
			return false;
	return platform::screen_w % 2 == 0;
}
static_assert(even_edges(), "blit writes words: each view's left edge must be even, its columns in fours");
placement place(const view & v) {
	int w = v.columns * v.xscale2 / 2, h = v.rows * v.yscale2 / 2;
	return placement { (screen_w - w) / 2, (screen_h - h) / 2, w, h };
}

// Two pixels as one 32-bit store: first at the lower address.
inline uint32_t two(uint32_t first, uint32_t second) {
#if __BYTE_ORDER__ == __ORDER_BIG_ENDIAN__
	return first << 16 | second;
#else
	return second << 16 | first;
#endif
}
typedef uint32_t __attribute__((may_alias)) word_alias;

// The renderer's frame onto the screen, scaled; black around it. The border is redrawn every
// frame because the platform may flip between VRAMs. The image is written a word (two pixels) at a
// time: the VRAM is word aligned, and so is each view's left edge (an even x0, screen_w even).
void blit(uint16_t * vram) {
	const view & v = views[view_index];
	const placement p = place(v);
	memset(vram, 0, p.y0 * screen_w * sizeof(uint16_t));
	memset(vram + (p.y0 + p.h) * screen_w, 0, (screen_h - p.y0 - p.h) * screen_w * sizeof(uint16_t));
	int prev = -1;
	for (int dy = 0; dy < p.h; dy++) {
		uint16_t * row = vram + (p.y0 + dy) * screen_w;
		memset(row, 0, p.x0 * sizeof(uint16_t));
		memset(row + p.x0 + p.w, 0, (screen_w - p.x0 - p.w) * sizeof(uint16_t));
		uint16_t * out = row + p.x0;
		int sr = dy * 2 / v.yscale2;
		if (sr == prev) { // the same source row again: copy the one just drawn
			memcpy(out, out - screen_w, p.w * sizeof(uint16_t));
			continue;
		}
		prev = sr;
		const renderer::pixel * in = fb + sr * renderer::width;
		word_alias * w = reinterpret_cast<word_alias *>(out);
		if (v.xscale2 == 6) // two columns, six pixels: three words
			for (int x = 0; x < renderer::width; x += 2, w += 3) {
				const uint32_t c0 = rgb2[in[x] & 0xFF], c1 = rgb2[in[x + 1] & 0xFF];
				w[0] = c0;
				w[1] = two(c0 & 0xFFFF, c1 & 0xFFFF);
				w[2] = c1;
			}
		else if (v.xscale2 == 3) // four columns, six pixels: each pair of columns as 2 and 1, as the rows are
			for (int x = 0; x < renderer::width; x += 4, w += 3) {
				const uint32_t c0 = rgb2[in[x]] & 0xFFFF, c1 = rgb2[in[x + 1]] & 0xFFFF;
				const uint32_t c2 = rgb2[in[x + 2]] & 0xFFFF, c3 = rgb2[in[x + 3]] & 0xFFFF;
				w[0] = two(c0, c0);
				w[1] = two(c1, c2);
				w[2] = two(c2, c3);
			}
		else
			for (int x = 0; x < renderer::width; x++)
				w[x] = rgb2[in[x] & 0xFF];
	}
}

// The arrows, shift held: looking up and down. Unlike the GBA, which has fewer keys, turning
// still works while looking. dt_us here and below is the frame's time, at most a quarter second.
void look(uint32_t k, uint32_t dt_us) {
	using namespace platform;
	const int32_t turn = flight::turn_for<1000000>(dt_us);
	if (k & key_shift)
		aim.tilt(flight::axis(k & key_up, k & key_down), turn);
	aim.turn(flight::axis(k & key_left, k & key_right), turn);
	aim.onto(cam);
}

// Forward and back on the arrows unless shift is held for looking.
int forward_of(uint32_t k) {
	using namespace platform;
	return (k & key_shift) ? 0 : flight::axis(k & key_up, k & key_down);
}

void fly(uint32_t k, uint32_t dt_us) {
	using namespace platform;
	flight::fly(cam, flight::step_for<1000000>(dt_us), forward_of(k), flight::axis(k & key_strafe_r, k & key_strafe_l),
	    flight::axis(k & key_rise, k & key_sink));
}

// Walking: the player's ticks due since the last frame (three at most, as on the GBA), then the
// camera between the last two.
void walk_frame(uint32_t k, uint32_t dt_us) {
	using namespace platform;
	tick_acc_us += dt_us;
	const int forward = forward_of(k), side = flight::axis(k & key_strafe_r, k & key_strafe_l);
	const uint32_t t0 = ticks();
	const int ran = walk_player::run_due(tick_acc_us, walk::tick_us, 3,
	    [&] { walk::tick(cam.yaw, forward, side, (k & key_rise) != 0, !(k & key_walk)); });
	if (ran)
		info.tick_us = ticks_to_us(ticks() - t0) / ran;
	walk::eye_between(walk_player::fraction_of(tick_acc_us, walk::tick_us), cam.pos);
}

// "0.8"
char * ms_text(uint32_t us, char * out) { return hud::tenths((us + 50) / 100, out); }

void draw_hud() {
	char line[64], num[16];
	char * p = hud::cat(line, hud::tenths(shown_fps10, num));
	p = hud::cat(p, " FPS R");
	p = hud::cat(p, hud::utoa((info.render_us + 500) / 1000, num));
	if (!flying) {
		p = hud::cat(p, " T");
		p = hud::cat(p, ms_text(info.tick_us, num));
	}
	hud::cat(p, "MS");
	// The text is marked nearest in the depth buffer, so the soldiers drawn later stay behind it.
	uint16_t * const over = renderer::zbuf;
	hud::text(fb, 2, 2, line, hud::white, over);
	// Under it the view, walking or flying, and the CPU's clock where it is known: "SHARP WALK 232MHZ".
	p = hud::cat(line, views[view_index].label);
	p = hud::cat(p, flying ? " FLY" : " WALK");
	if (const int mhz = platform::clock_mhz()) {
		p = hud::cat(p, " ");
		p = hud::cat(p, hud::utoa(static_cast<uint32_t>(mhz), num));
		p = hud::cat(p, "MHZ");
	}
	if (lit && renderer::has_lightmaps())
		hud::cat(p, " LIT");
	hud::text(fb, 2, 14, line, hud::white, over);
	if (const char * held = troupe.held_name()) { // "OAR" under them (the font's letters are capitals), and "HIT" while a swing that hit lasts
		p = hud::cat(line, held);
		if (troupe.swinging() && troupe.hits())
			hud::cat(p, " HIT");
		hud::text(fb, 2, 26, line, hud::white, over);
	}
	char said[cast::troupe::caption_rows][cast::troupe::caption_cols + 1];
	const int rows = troupe.caption(said);
	const int last = renderer::view_rows() - (help_us ? 62 : 14); // above the help while it shows
	for (int i = 0; i < rows; i++)
		hud::text(fb, (hud::columns - static_cast<int>(strlen(said[i])) * 4) / 2, last - (rows - 1 - i) * 12,
		    said[i], hud::white, over);
	if (banner_us && banner) {
		hud::text(fb, (hud::columns - static_cast<int>(strlen(banner)) * 4) / 2, renderer::view_rows() / 3, banner,
		    hud::white, over);
		hud::text(fb, (hud::columns - static_cast<int>(strlen(memory_line)) * 4) / 2, // what the sprites took, and what is left
		    renderer::view_rows() / 3 + 12, memory_line, hud::white, over);
	}
	if (help_us) {
		static const char * const fly_help[] = { "ARROWS MOVE  SHIFT LOOK", "4 6 STRAFE  8 2 UP DOWN",
		                                          "F4 WALK  EXE NEXT CAMERA", "F1-3 F5 VIEW F6 MHZ OPTN LIT" };
		static const char * const walk_help[] = { "ARROWS MOVE  SHIFT LOOK", "4 6 STRAFE 8 JUMP ALPHA WALK",
		                                           "5 SWING  F4 FLY  EXE NEXT", "F1-3 F5 VIEW F6 MHZ OPTN LIT" };
		const char * const * help = flying ? fly_help : walk_help;
		const int lines = 4;
		for (int i = 0; i < lines; i++)
			hud::text(fb, 2, renderer::view_rows() - 12 * lines + 12 * i, help[i], hud::white, over);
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
	else
		walk::park(); // nobody bumps into a player who isn't there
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

// The credits (story_manager.gd's): six screens, each fading in over a second, then waiting for
// 5 or EXE to go on; after the last, a fade to black, and the game is over. Each screen is a
// picture in the resource pack (credits1 to credits6), read into RAM while it shows.
int credits_screen = 0; // 1 to 6, 7 fading out, 8 over; 0 none
uint32_t credits_us = 0; // since this screen came
const uint8_t * credits_data = nullptr;

void show_credits(int screen) {
	if (credits_data)
		platform::free_resource(credits_data);
	credits_data = nullptr;
	credits_screen = screen;
	credits_us = 0;
	if (screen > 6)
		return;
	int n;
	const resources::entry * e = resources::entries(platform::resource_index(), n);
	char name[] = "credits0";
	name[7] = static_cast<char>('0' + screen);
	for (int i = 0; e && i < n; i++)
		if (e[i].kind == resources::kind_image && strcmp(e[i].name, name) == 0)
			credits_data = platform::load_resource(e[i]);
}

// The screen as it shows now: its picture in the middle of the black, faded in (or out).
void draw_credits(uint16_t * vram) {
	memset(vram, 0, screen_w * screen_h * sizeof(uint16_t));
	const resources::image * im = reinterpret_cast<const resources::image *>(credits_data);
	if (!im || im->magic != resources::kind_image || credits_screen > 7)
		return;
	const uint32_t fade_us = 1000000;
	const uint32_t t = credits_screen == 7 ? fade_us - (credits_us < fade_us ? credits_us : fade_us)
	                                     : credits_us < fade_us ? credits_us : fade_us;
	const int level = static_cast<int>(t * 256 / fade_us); // of 256
	uint16_t colours[16];
	for (int i = 0; i < 16; i++) {
		const uint16_t c = im->colours[i];
		colours[i] = static_cast<uint16_t>((((c >> 11) * level) >> 8) << 11 | ((((c >> 5) & 63) * level) >> 8) << 5 |
		                                   (((c & 31) * level) >> 8));
	}
	const int x0 = (screen_w - im->w) / 2, y0 = (screen_h - im->h) / 2;
	const uint8_t * px = im->pixels();
	for (int y = 0; y < im->h; y++) {
		uint16_t * row = vram + (y0 + y) * screen_w + x0;
		for (int x = 0; x < im->w; x += 2, px++) {
			row[x] = colours[*px >> 4];
			row[x + 1] = colours[*px & 15];
		}
	}
}

// A frame of the credits: 5 or EXE, once a screen has faded in, goes on.
void credits_frame(uint32_t pressed, uint32_t frame_us) {
	credits_us += frame_us;
	const bool ready = credits_us >= 1000000;
	if (credits_screen <= 6 && ready && (pressed & (platform::key_attack | platform::key_next))) {
		if (credits_screen < 6) {
			show_credits(credits_screen + 1);
		} else { // the last: it fades out, keeping its picture
			credits_screen = 7;
			credits_us = 0;
		}
	} else if (credits_screen == 7 && ready) {
		show_credits(8); // over: black
	}
	draw_credits(platform::vram());
	platform::present();
}

// dt_us of the cast, then one think of the story with the player where it is now and the cast
// doing what it says: true when it goes into the cathedral.
bool tell_story(uint32_t dt_us) {
	if (flying)
		memcpy(seen.pos[story::PLAYER], cam.pos, sizeof cam.pos);
	else
		walk::origin(seen.pos[story::PLAYER]);
	troupe.use_world(walk::world(), walk::generation());
	troupe.step(dt_us / 1000, seen);
	troupe.report(seen);
	story::command said[8];
	const int n = tale.think(seen, said, 8);
	bool cathedral = false;
	for (int i = 0; i < n; i++) {
		if (said[i].what == story::act::load_level_2)
			cathedral = true;
		if (said[i].what == story::act::credits)
			show_credits(1);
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

// Whose sheets map l has no use for: the island has no golem, and the cathedral no soldiers. The
// rest (the darklings, the props, the fires) both have.
bool not_on(int l, const char * name) {
	static const char * const island_only[] = { "bob", "jeff", "fred" };
	if (l == island)
		return strcmp(name, "golem") == 0;
	for (const char * n : island_only)
		if (strcmp(name, n) == 0)
			return true;
	return false;
}

// The sprite sheets in the resource pack that map l uses, read into RAM in place of the last
// map's, so that the two maps' together needn't fit. Null, or why there are none or not all; and
// memory_line says how much they took and how much RAM is left.
const char * load_sprites(int l) {
	sprites::clear();
	for (int i = 0; i < num_loaded; i++)
		platform::free_resource(loaded[i]);
	num_loaded = 0;
	sprite_bytes = 0;
	const uint8_t * index = platform::resource_index();
	int n;
	const resources::entry * e = resources::entries(index, n);
	const char * missing = nullptr;
	if (!e) {
		missing = "NO WANDERYN.RES: NO SPRITES";
	} else {
		int wanted = 0, added = 0;
		for (int i = 0; i < n; i++)
			if (e[i].kind == resources::kind_sprites && !not_on(l, e[i].name)) {
				wanted++;
				if (const uint8_t * blob = num_loaded < max_loaded ? platform::load_resource(e[i]) : nullptr) {
					loaded[num_loaded++] = blob;
					added += sprites::add(blob);
					sprite_bytes += e[i].size;
				}
			}
		if (added < wanted)
			missing = "SPRITES DID NOT ALL LOAD";
	}
	char num[12];
	char * p = hud::cat(memory_line, "SPRITES ");
	p = hud::cat(p, hud::utoa((sprite_bytes + 512) / 1024, num));
	p = hud::cat(p, "K");
	if (const uint32_t left = platform::free_ram(); left != UINT32_MAX) {
		p = hud::cat(p, " RAM FREE ");
		p = hud::cat(p, hud::utoa(left / 1024, num));
		hud::cat(p, "K");
	}
	return missing;
}

} // namespace

bool init(const level & island_level, const level & cathedral_level) {
	levels[island] = island_level;
	levels[cathedral] = cathedral_level;
	view_index = sharp_view;
	platform::fast_clock(fast_cpu);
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
	see_points(levels[l].map);
	sprites_missing = load_sprites(l);
	troupe.enter(levels[l].map);
	renderer::keep_depth(troupe.has_sprites()); // the cathedral's props, behind its walls
	if (l == island)
		tale.set_step(story::FIRST_STEP);
	else if (tale.get_step() < story::LEVEL_2) // walked into straight away, as level_loader.gd lets the game
		tale.set_step(story::LEVEL_2);
	const uint16_t * pal = renderer::palette();
	for (int i = 0; i < 256; i++)
		rgb2[i] = to_rgb565(pal[i]) * 0x10001u;
	set_view(view_index); // renderer::init sets its own
	tour_pos = -1; // EXE then tours the map's cameras
	flying = false;
	jump_to(0); // the player start, as in the game: on the island, the lifeboat at its south tip
	banner = sprites_missing ? sprites_missing : l == island ? "THE ISLAND" : "THE CATHEDRAL";
	banner_us = 2000000;
	return true;
}

int current_level() { return level_now; }

int story_step() { return tale.get_step(); }

int darklings(char * out, int size) { return troupe.darklings_report(out, size); }

const char * golem(int32_t & health) { return troupe.golem_report(health); }

void set_view(int v) {
	view_index = v;
	renderer::set_view(views[v].rows, views[v].focal, views[v].columns);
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
	if (credits_screen) { // the game stands still behind them, as in story_manager.gd
		credits_frame(pressed, info.frame_us);
		return true;
	}
	if (pressed & key_view1)
		set_view(0);
	if (pressed & key_view2)
		set_view(1);
	if (pressed & key_view3)
		set_view(2);
	if (pressed & key_view4)
		set_view(sharp_view);
	if (pressed & key_clock)
		platform::fast_clock(fast_cpu = !fast_cpu);
	if (pressed & key_light)
		renderer::set_lighting(lit = !lit);
	if (pressed & key_mode)
		set_flying(!flying);
	if (pressed & key_next)
		next_camera();
	if ((pressed & key_attack) && !flying)
		troupe.swing(cam.pos, cam.yaw, cam.pitch);
	const uint32_t dt_us = info.frame_us < 250000 ? info.frame_us : 250000; // a stall moves a quarter second
	look(k, dt_us);
	if (flying)
		fly(k, dt_us);
	else
		walk_frame(k, dt_us);
	if (tell_story(dt_us))
		enter(cathedral); // into the cathedral, as the game does

	uint32_t t0 = ticks();
	renderer::render(cam, fb);
	info.render_us = ticks_to_us(ticks() - t0);
	draw_hud();
	uint16_t * const screen = vram();
	blit(screen);
	// The soldiers at the screen's own resolution, over the frame where blit() put it.
	const view & v = views[view_index];
	const placement p = place(v);
	troupe.draw(sprites::screen { screen, screen_w, p.x0, p.y0, v.xscale2, v.yscale2 }, cam.pos);
	present();
	return true;
}

} // namespace demo
