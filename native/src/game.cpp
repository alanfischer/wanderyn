// See game.h. The flight is native/src/flight.h's, timed in microseconds. The walk is the shared
// player (walk_player.h), through walk.h. The world ticks at 20 Hz, whatever the frame rate: the
// player's look, walk or flight, the cast (cast.h) and the story, each tick with the keys held in
// the frame it falls in, so that the same keys tick by tick play out the same on every machine.
// The frame is drawn between the last two ticks: the camera, and the cast where they were. Everything of the machine is platform.h's: the frame and its views, the
// actions, the clock, the resource pack, the credits' pictures. On the GBA this file's variables
// are in EWRAM (gba.ld).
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
constexpr int max_loaded = 32;
const uint8_t * loaded[max_loaded]; // the sheets read for this map, to free for the next
int num_loaded = 0;
uint32_t banner_us = 0;

int view_index = 0;
bool fast_cpu = true; // the CPU's clock fast, where the machine has a choice (act_clock toggles)
[[maybe_unused]] bool lit = true; // the maps' lightmaps, where they have them (act_light toggles)
renderer::camera cam;
flight::aim aim; // finer than cam's yaw and pitch
// cam and aim are the last tick's. The tick before's, to draw between them: the aim, and flying,
// the camera's place (walking, walk.h keeps the player's).
flight::aim aim_before;
int32_t flown_before[3];
uint32_t pressed_unticked; // presses since the last tick, for the next
uint32_t ticks_so_far;
uint32_t (*each_tick)() = nullptr; // each tick's keys, if not the frame's (drive)
uint32_t tick_held_before; // each_tick's keys at the tick before, for presses
second second_now; // the last whole second's
// In the cathedral, the next camera steps through these of its cameras (its busiest views), then
// the rest.
constexpr int tour[] = { 28, 44, 10, 63, 5, 57, 2 };
constexpr int tour_len = sizeof tour / sizeof tour[0];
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
bool flying = false; // walking by default
uint32_t tick_acc_us; // time not yet ticked

using namespace platform;

// Looking up and down, and turning, for dt_us.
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

// The last tick's place and aim are the tick before's too: nothing to draw between, after a jump.
void settle() {
	aim_before = aim;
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
	// What the soldiers say, at the bottom, above the key help while it shows, below the lines above.
	int help_lines = 0;
	while (help_lines < 4 && help(help_lines, flying))
		help_lines++;
	const int help_y = renderer::view_rows() - 12 * help_lines; // the key help, at the bottom
	const int last = help_us ? help_y - 14 : renderer::view_rows() - 14;
	char said[cast::troupe::caption_rows][cast::troupe::caption_cols + 1];
	const int rows = troupe.caption(said, (last - top) / 12 + 1);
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
			hud::text(fb, 2, help_y + 12 * i, help(i, flying), hud::white, over);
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
	walk::eye_between(1 << 16, cam.pos);
	settle();
}

void set_flying(bool f) {
	flying = f;
	if (!flying)
		land();
	else
		walk::park(); // nobody bumps into a player who isn't there
	settle();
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
// act_attack, act_next_camera or act_rise to go on; after the last, a fade to black, and the game is over: any
// press then starts it again from the beginning.
// Each screen is a picture in the resource pack (credits1 to credits6), loaded while it shows.
int credits_screen = 0; // 1 to 6, 7 fading out, 8 over; 0 none
uint32_t credits_us = 0; // since this screen came
const uint8_t * credits_data = nullptr;

void show_credits(int screen) {
	if (credits_data)
		free_resource(credits_data);
	credits_data = nullptr;
	credits_screen = screen;
	credits_us = 0;
	if (screen > 6)
		return;
	int n;
	const resources::entry * e = resources::entries(resource_index(), n);
	char name[] = "credits0";
	name[7] = static_cast<char>('0' + screen);
	for (int i = 0; e && i < n; i++)
		if (e[i].kind == resources::kind_image && strcmp(e[i].name, name) == 0)
			credits_data = load_resource(e[i]);
}

constexpr uint32_t fade_us = 1000000;

// The game from its beginning: init() starts it, and so does a press after the credits.
bool start_game() {
	credits_screen = 0;
	help_us = help_for_us;
	return enter(island);
}

// A tick of the credits: a press, once a screen has faded in, goes on.
void credits_tick(uint32_t pressed) {
	credits_us += walk::tick_us;
	const bool ready = credits_us >= fade_us;
	if (credits_screen <= 6 && ready && (pressed & (act_attack | act_next_camera | act_rise))) {
		if (credits_screen < 6) {
			show_credits(credits_screen + 1);
		} else { // the last: it fades out, keeping its picture
			credits_screen = 7;
			credits_us = 0;
		}
	} else if (credits_screen == 7 && ready) {
		show_credits(8); // over: black
	} else if (credits_screen == 8 && pressed) {
		start_game();
	}
}

// The credits' frame: since_us after their last tick.
void credits_frame(uint32_t since_us) {
	const resources::image * im = reinterpret_cast<const resources::image *>(credits_data);
	if (!im || im->magic != resources::kind_image || credits_screen > 7) {
		show_picture(nullptr, 0);
		return;
	}
	const uint32_t t = credits_us + since_us < fade_us ? credits_us + since_us : fade_us;
	show_picture(im, static_cast<int>((credits_screen == 7 ? fade_us - t : t) * 256 / fade_us));
}

// The music the story asks for (story_manager.gd's MUSIC), as its pack entry is named; null for
// MUSIC_STOP. And each map's own (island.tscn's and cathedral.tscn's music_path).
const char * music_of(int m) {
	switch (m) {
	case story::MUSIC_CATHEDRAL:
		return "music_cathedral";
	case story::MUSIC_BATTLE:
		return "music_battle";
	case story::MUSIC_FALLEN:
		return "music_fallen";
	default:
		return nullptr;
	}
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
	seen.sword = troupe.held_name() && strcmp(troupe.held_name(), "Sword") == 0;
	story::command said[8];
	const int n = tale.think(seen, said, 8);
	bool cathedral = false;
	for (int i = 0; i < n; i++) {
		if (said[i].what == story::act::load_level_2)
			cathedral = true;
		if (said[i].what == story::act::credits)
			show_credits(1);
		if (said[i].what == story::act::play)
			play_music(music_of(said[i].arg));
		if (said[i].what == story::act::say && said[i].who >= story::BOB && said[i].who < story::actors) {
			// The recording, assets/voices/<who>Line<n>.ogg: its pack entry's name ("jeffLine3").
			static const char * const who[] = { "bob", "jeff", "fred" };
			char name[16], num[12];
			hud::cat(hud::cat(hud::cat(name, who[said[i].who - story::BOB]), "Line"), hud::utoa(said[i].arg, num));
			play_voice(name);
		}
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

// The sprite sheets in the resource pack that map l uses, loaded in place of the last map's, so
// that the two maps' together needn't fit. Null, or why there are none or not all.
const char * load_sprites(int l) {
	sprites::clear();
	for (int i = 0; i < num_loaded; i++)
		free_resource(loaded[i]);
	num_loaded = 0;
	const uint8_t * index = resource_index();
	int n;
	const resources::entry * e = resources::entries(index, n);
	const char * missing = nullptr;
	if (!e) {
		missing = "NO SPRITES: SOLDIERS UNSEEN";
	} else {
		int wanted = 0, added = 0;
		for (int i = 0; i < n; i++)
			if (e[i].kind == resources::kind_sprites && !not_on(l, e[i].name)) {
				wanted++;
				if (const uint8_t * blob = num_loaded < max_loaded ? load_resource(e[i]) : nullptr) {
					loaded[num_loaded++] = blob;
					added += sprites::add(blob);
				}
			}
		if (added < wanted)
			missing = "SPRITES DID NOT ALL LOAD";
	}
	return missing;
}

} // namespace

bool init(const level & island_level, const level & cathedral_level) {
	levels[island] = island_level;
	levels[cathedral] = cathedral_level;
	view_index = 0;
	fast_clock(fast_cpu);
	if (!start_game())
		return false;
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
	sprites_missing = load_sprites(l);
	troupe.enter(levels[l].map);
#ifdef RENDER_DEPTH
	renderer::keep_depth(troupe.has_sprites()); // the cathedral's props, behind its walls
#endif
	if (l == island)
		tale.set_step(story::FIRST_STEP);
	else if (tale.get_step() < story::LEVEL_2) // walked into straight away, as level_loader.gd lets the game
		tale.set_step(story::LEVEL_2);
	set_palette(renderer::palette());
	play_music(l == island ? "music_island" : "music_cathedral");
	set_view(view_index); // renderer::init sets its own
	tour_pos = -1; // the next camera then tours the map's cameras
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

uint32_t ticks_run() { return ticks_so_far; }

void drive(uint32_t (*keys)()) { each_tick = keys; }

const second & last_second() { return second_now; }

uint64_t world_hash() {
	uint64_t h = 14695981039346656037ull;
	auto mix = [&](int64_t v) {
		for (int i = 0; i < 8; i++, v >>= 8)
			h = (h ^ static_cast<uint8_t>(v)) * 1099511628211ull;
	};
	int32_t o[3];
	walk::origin(o);
	for (int i = 0; i < 3; i++)
		mix(flying ? cam.pos[i] : o[i]);
	mix(aim.yaw8), mix(aim.pitch8), mix(tale.get_step()), mix(level_now);
	return troupe.hash(h);
}

bool in_credits() { return credits_screen != 0; }

bool autopilot_view(autopilot & out) {
	memcpy(out.eye, cam.pos, sizeof out.eye);
	out.yaw = cam.yaw;
	out.pitch = cam.pitch;
	out.flying = flying;
	out.step = tale.get_step();
	out.held = troupe.held_name();
	memcpy(out.actor, seen.pos, sizeof out.actor);
	for (int a = 0; a < story::actors; a++)
		out.present[a] = seen.present[a];
	memcpy(out.point, seen.at, sizeof out.point);
	for (int p = 0; p < story::points; p++)
		out.has_point[p] = seen.has[p];
	out.has_foe = troupe.nearest_foe(cam.pos, out.foe, out.foe_golem, autopilot::foe_reach);
	out.has_oar = troupe.weapon_at("Oar", out.oar);
	out.has_crossbow = troupe.weapon_at("Crossbow", out.crossbow);
	out.has_sword = troupe.weapon_at("Sword", out.sword);
	return true;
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
	aim = flight::aim { (yaw & 1023) << 8, 0 };
	aim.onto(cam);
	if (!flying)
		land();
	settle();
}

void jump_to(int i) {
	cam = renderer::get_camera(i % renderer::num_cameras());
	aim = flight::aim::of(cam);
	if (!flying)
		land();
	settle();
}

// One tick of the world, with keys k held and pressed: flying or walking, the player's swing,
// look and move, then the cast and the story.
static void tick(uint32_t k, uint32_t pressed) {
	aim_before = aim;
	memcpy(flown_before, cam.pos, sizeof flown_before);
	if (pressed & act_fly)
		set_flying(!flying);
	if ((pressed & act_attack) && !flying)
		troupe.swing(cam.pos, cam.yaw, cam.pitch);
	look(k, walk::tick_us);
	if (flying) {
		fly(k, walk::tick_us);
	} else {
		walk::tick(cam.yaw, forward_of(k), side_of(k), (k & act_rise) != 0, !(k & act_walk));
		walk::eye_between(1 << 16, cam.pos);
	}
	if (tell_story(walk::tick_us)) { // into the cathedral, as the game does, holding what the player held
		const char * held = troupe.held_name();
		if (enter(cathedral))
			troupe.carry(held);
	}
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
	if (!credits_screen) { // the frame's own keys: the view, the camera, the clock, the light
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
	// frame), each with the frame's keys or each_tick's. The credits tick too, the game standing
	// still behind them, as in story_manager.gd.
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
		if (credits_screen)
			credits_tick(tp);
		else
			tick(tk, tp);
		if (ticks_so_far % 20 == 0) {
			second_now = second { ticks_so_far, world_hash(), level_now, tale.get_step(), { cam.pos[0], cam.pos[1], cam.pos[2] },
				                  cam.yaw, troupe.held_name() };
		}
	}
	if (ran)
		info.tick_us = ticks_to_us(ticks() - t0) / ran;
	if (credits_screen) {
		credits_frame(tick_acc_us);
		return true;
	}

	// The camera between the last two ticks.
	const int32_t a = walk_player::fraction_of(tick_acc_us, walk::tick_us);
	renderer::camera view = cam;
	const flight::aim between { aim_before.yaw8 + static_cast<int32_t>((int64_t(aim.yaw8) - aim_before.yaw8) * a >> 16),
		                        aim_before.pitch8 + static_cast<int32_t>((int64_t(aim.pitch8) - aim_before.pitch8) * a >> 16) };
	between.onto(view);
	if (flying)
		for (int i = 0; i < 3; i++)
			view.pos[i] = flown_before[i] + static_cast<int32_t>((int64_t(cam.pos[i]) - flown_before[i]) * a >> 16);
	else
		walk::eye_between(a, view.pos);

	renderer::pixel * const fb = platform::frame();
	sprites_ahead(shown, troupe.visible(view.pos, a, shown));
	uint32_t t0r = ticks();
	renderer::render(view, fb);
	info.render_us = ticks_to_us(ticks() - t0r);
	frame_drawn();
	draw_hud(fb);
	present();
	return true;
}

} // namespace game
