// See game.h. The frame, the ticks, the player and the HUD are the engine's (../engine/loop.h); this
// is what Wanderyn does in them, as app.h asks: the cast (cast.h) and the story each tick, the
// way from the island to the cathedral, and the credits. On the GBA this file's variables are in
// EWRAM (gba.ld).
#include "game.h"

#include <string.h>

#include "app.h"
#include "cast.h"
#include "hud.h"
#include "loop.h"
#include "platform.h"
#include "story.h"
#include "walk.h"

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
second second_now; // the last whole second's
bool second_wanted = false; // someone reads it (last_second): the world's hash takes a while
// In the cathedral, the next camera steps through these of its cameras (its busiest views).
constexpr int tour[] = { 28, 44, 10, 63, 5, 57, 2 };
constexpr int tour_len = sizeof tour / sizeof tour[0];

// The map's story points (its wanderyn_story entities), for the story to see.
void see_points(const uint8_t * blob) {
	seen = story::facts<int32_t> {};
	int n;
	const map::entity * e = map::entities(blob, n);
	for (int i = 0; i < n; i++) {
		if (!e[i].is("wanderyn_story"))
			continue;
		const story::Point p = story::point_of(e[i].get("targetname"), e[i].number("number"));
		if (p != story::no_point) {
			memcpy(seen.at[p], e[i].pos, sizeof seen.at[p]);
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

constexpr uint32_t fade_us = 1000000;

// The game from its beginning: init() starts it, and so does a press after the credits.
bool start_game() {
	credits_screen = 0;
	loop::show_help();
	return enter(island);
}

// A tick of the credits: a press, once a screen has faded in, goes on.
void credits_tick(uint32_t pressed) {
	credits_us += walk::tick_us;
	const bool ready = credits_us >= fade_us;
	if (credits_screen <= 6 && ready && (pressed & (platform::act_attack | platform::act_next_camera | platform::act_rise))) {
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
		platform::show_picture(nullptr, 0);
		return;
	}
	const uint32_t t = credits_us + since_us < fade_us ? credits_us + since_us : fade_us;
	platform::show_picture(im, static_cast<int>((credits_screen == 7 ? fade_us - t : t) * 256 / fade_us));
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
	loop::player(seen.pos[story::PLAYER]);
	troupe.use_world(walk::world(), walk::generation());
	troupe.face(loop::aim().yaw8 >> 8);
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
			platform::play_music(music_of(said[i].arg));
		if (said[i].what == story::act::say && said[i].who >= story::BOB && said[i].who < story::actors) {
			// The recording, assets/voices/<who>Line<n>.ogg: its pack entry's name ("jeffLine3").
			static const char * const who[] = { "bob", "jeff", "fred" };
			char name[16], num[12];
			hud::cat(hud::cat(hud::cat(name, who[said[i].who - story::BOB]), "Line"), hud::utoa(said[i].arg, num));
			platform::play_voice(name);
		}
		troupe.obey(said[i]);
		troupe.see(said[i]);
	}
	return cathedral;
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

bool on_this(const char * name) { return !not_on(level_now, name); }

} // namespace

bool init(const level & island_level, const level & cathedral_level) {
	levels[island] = island_level;
	levels[cathedral] = cathedral_level;
	loop::start();
	if (!start_game())
		return false;
	loop::started();
	return true;
}

bool enter(int l) {
	if (!loop::load(levels[l]))
		return false;
	level_now = l;
	see_points(levels[l].map);
	const loop::sheets had = loop::load_sheets(on_this, anims::count);
	troupe.enter(levels[l].map);
#ifdef RENDER_DEPTH
	renderer::keep_depth(troupe.has_sprites()); // the cathedral's props, behind its walls
#endif
	if (l == island)
		tale.set_step(story::FIRST_STEP);
	else if (tale.get_step() < story::LEVEL_2) // walked into straight away, as level_loader.gd lets the game
		tale.set_step(story::LEVEL_2);
	platform::play_music(l == island ? "music_island" : "music_cathedral");
	const char * banner = had == loop::sheets::no_pack ? "NO SPRITES: SOLDIERS UNSEEN"
	                    : had == loop::sheets::some    ? "SPRITES DID NOT ALL LOAD"
	                    : l == island                  ? "THE ISLAND"
	                                                   : "THE CATHEDRAL";
	// At the player start, as in the game: on the island, the lifeboat at its south tip.
	if (l == cathedral && renderer::num_cameras() > 63)
		loop::begin(banner, tour, tour_len);
	else
		loop::begin(banner);
	return true;
}

int current_level() { return level_now; }

int story_step() { return tale.get_step(); }

int darklings(char * out, int size) { return troupe.darklings_report(out, size); }

const char * golem(int32_t & health) { return troupe.golem_report(health); }

const second & last_second() {
	second_wanted = true;
	return second_now;
}

uint64_t world_hash() {
	uint64_t h = 14695981039346656037ull;
	auto mix = [&](int64_t v) {
		for (int i = 0; i < 8; i++, v >>= 8)
			h = (h ^ static_cast<uint8_t>(v)) * 1099511628211ull;
	};
	int32_t at[3];
	loop::player(at);
	for (int i = 0; i < 3; i++)
		mix(at[i]);
	mix(loop::aim().yaw8), mix(loop::aim().pitch8), mix(tale.get_step()), mix(level_now);
	return troupe.hash(h);
}

bool in_credits() { return credits_screen != 0; }

bool autopilot_view(autopilot & out) {
	const renderer::camera & cam = loop::camera();
	memcpy(out.eye, cam.pos, sizeof out.eye);
	out.yaw = cam.yaw;
	out.pitch = cam.pitch;
	out.flying = loop::flying();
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

} // namespace game

// What the engine asks of the game (app.h).
namespace app {

using namespace game;

void tick() {
	if (tell_story(walk::tick_us)) { // into the cathedral, as the game does, holding what the player held
		const char * held = troupe.held_name();
		if (enter(cathedral))
			troupe.carry(held);
	}
}

void attack() {
	const renderer::camera & cam = loop::camera();
	troupe.swing(cam.pos, cam.yaw, cam.pitch);
}

void ticked() {
	const uint32_t t = loop::ticks_run();
	if (second_wanted && t % 20 == 0) {
		const renderer::camera & cam = loop::camera();
		second_now = second { t, world_hash(), level_now, tale.get_step(), { cam.pos[0], cam.pos[1], cam.pos[2] },
			                  cam.yaw, troupe.held_name() };
	}
}

// The credits: the game stands still behind them, as in story_manager.gd.
bool screen() { return credits_screen != 0; }
void screen_tick(uint32_t pressed) { credits_tick(pressed); }
void screen_frame(uint32_t since_us) { credits_frame(since_us); }

const sprites::item * sprites(const int32_t eye[3], int32_t a, int & n) {
	n = troupe.visible(eye, a, shown);
	return shown;
}

int caption(caption::rows & out, int rows_max) { return troupe.caption(out, rows_max); }

} // namespace app
