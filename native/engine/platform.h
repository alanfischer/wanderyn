// What the engine and a game need of a machine: the one boundary between the shared code and each
// build (app.h is the engine's other side, what it needs of a game). Every native build fills it in: the fx-CG50 (cg50/src/platform_gint.cpp, on cg50/src/
// screen.cpp), its PC simulator (cg50/sim/main.cpp, on the same screen.cpp) and the GBA
// (gba/src/platform_gba.cpp). The game calls nothing else of the machine.
//
// It is written for software renderers on small machines: the renderer draws its frame
// (render.h: renderer::width x max_rows cells, each a palette index twice) into memory the
// platform gives, and the platform shows it however it can (scaled and turned into RGB565 on the
// calculator, shown as it is by mode 4 on the GBA). Sprites are a list the game hands over each
// frame; the platform draws them as it can (in software over the scaled frame on the calculator).
//
// Plain functions, each defined once by the build's own file: no virtual calls, so nothing
// costs more than calling the machine directly.
#pragma once
#include <stdint.h>

#include "render.h"
#include "resources.h"
#include "sprites.h"

namespace platform {

// The frame the renderer draws into and the HUD writes on: renderer::max_cells pixels (render.h),
// the view's columns by its rows. On the GBA it is the hidden page of the screen itself.
renderer::pixel * frame();
// The map's 256 colours (BGR555, render.h's palette()), each time a map is loaded.
void set_palette(const uint16_t * colours);

// A view: how many rows and columns the renderer draws and its vertical focal length
// (renderer::set_view; columns 240 only with RENDER_WIDE), and its name for the HUD. The platform
// has as many as suit its screen, the default first.
struct view {
	int rows, focal, columns;
	const char * label;
};
int num_views();
const view & view_of(int v);
// The display set up for view v (the game sets the renderer's side).
void show_view(int v);

// A frame, in three steps. First its sprites, the farthest first (cast.h's troupe::visible), before
// the renderer draws it: a platform that draws them into the frame marks where they stand
// (render.h's watch_leaf). Then frame_drawn(), once the renderer has drawn it and before the HUD
// goes on: such a platform draws them there, under the text. Then present() shows the frame, at
// the next vertical blank or at once; a platform that draws its sprites over the frame, at the
// screen's own resolution, draws them there.
void sprites_ahead(const sprites::item * items, int n);
void frame_drawn();
void present();

// The player's actions, as the machine's keys give them: held now.
enum action : uint32_t {
	act_forward = 1u << 0,
	act_back = 1u << 1,
	act_turn_left = 1u << 2,
	act_turn_right = 1u << 3,
	act_look_up = 1u << 4,
	act_look_down = 1u << 5,
	act_strafe_left = 1u << 6,
	act_strafe_right = 1u << 7,
	act_rise = 1u << 8, // jump, walking; up, flying
	act_sink = 1u << 9, // down, flying
	act_walk = 1u << 10, // held: walk, not run
	act_fly = 1u << 11, // pressed: fly from here, or walk from here
	act_next_camera = 1u << 12, // pressed: the next of the map's cameras
	act_view_next = 1u << 13, // pressed: the next view
	act_view_prev = 1u << 14,
	act_view_0 = 1u << 15, // pressed: that view; act_view_0 << v for view v, up to 4
	act_quit = 1u << 19, // leave the game, where the machine has somewhere to go back to
	act_attack = 1u << 20, // pressed: swing or fire what the player holds; on in the credits
	act_clock = 1u << 21, // pressed: the CPU's clock fast, or back (where the machine has a choice)
	act_light = 1u << 22, // pressed: the maps' lightmaps on or off (with RENDER_LIGHT)
};
uint32_t actions();
// The keys, for the key help shown at the start: up to four short lines, upper case (the HUD's
// font), for walking or flying. Null past the last.
const char * help(int line, bool flying);

uint32_t ticks(); // a free-running counter that counts up, wrapping
uint32_t ticks_to_us(uint32_t ticks); // a difference of ticks() in microseconds

// Fast RAM to copy a map's textures into, if they fit (renderer::init's tex_ram), and its size;
// null to read them in place.
uint8_t * texture_ram(uint32_t & size);

// The resource pack (resources.h): its header and entries, or null if there is none. On the
// calculator Wanderyn.res beside the add-in, read into RAM; on the GBA, in the cartridge. And an
// entry's data, where it stays till it is freed: read into RAM, or in place where the machine can
// read it there; null if it can't be.
const uint8_t * resource_index();
const uint8_t * load_resource(const resources::entry & e);
void free_resource(const uint8_t * data);
// Bytes of RAM still free for more (UINT32_MAX where it isn't counted, as on the PC).
uint32_t free_ram();

// The CPU's clock: fast (the fx-CG50's 232 MHz, gint's and Ptune's F4) or as it was when the game
// started, which it is again on leaving. And the clock now, MHz (0 where it isn't known). Where the
// machine has one clock, nothing.
void fast_clock(bool on);
int clock_mhz();

// Sound, where the machine has it (the GBA; the calculator has none and does nothing): a
// recording in the resource pack (resources.h's sound), by its entry's name. play_music starts
// that music from its start, unless it is already playing (null stops it); it plays once, as the
// game's does. play_voice plays a line over the music, which is quieter till the line is over.
void play_music(const char * name);
void play_voice(const char * name);

// A still in place of the game (the credits): picture im (resources.h's, null for none) in the
// middle of the black, its colours times level (of 256), shown at once. The picture fits the
// screen: the build packs it to.
void show_picture(const resources::image * im, int level);

} // namespace platform
