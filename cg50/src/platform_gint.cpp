// The fx-CG50 add-in's side of platform.h, on gint (the fxSDK's kernel): its VRAM and dupdate(),
// its keyboard, a free-running TMU for the clock, the CPU's clock speed, and Wanderyn.res from the
// storage memory. The screen, the views and the key help are cg50.cpp's, shared with the
// simulator. Built by CMakeLists.txt, with `fxsdk build-cg`.
#include <gint/clock.h>
#include <gint/display.h>
#include <gint/gint.h>
#include <gint/keyboard.h>
#include <gint/kmalloc.h>
#include <gint/mpu/tmu.h>
#include <gint/timer.h>

#include <fcntl.h>
#include <unistd.h>

#include "cg50.h"
#include "game.h"
#include "platform.h"

// mapdata.S: the island and the cathedral and their hulls, --big-endian.
extern "C" const uint8_t island_blob[], island_hulls[], cathedral_blob[], cathedral_hulls[];

namespace cg50 {
uint16_t * vram() { return gint_vram; }
void update() { dupdate(); }
} // namespace cg50

namespace platform {

uint32_t actions() {
	clearevents(); // brings keydown() up to date
	if (keydown(KEY_MENU)) {
		gint_osmenu(); // the calculator's main menu; the game carries on when it comes back
		clearevents();
		return 0;
	}
	cg50::keys k;
	k.up = keydown(KEY_UP);
	k.down = keydown(KEY_DOWN);
	k.left = keydown(KEY_LEFT);
	k.right = keydown(KEY_RIGHT);
	k.shift = keydown(KEY_SHIFT);
	k.four = keydown(KEY_4);
	k.six = keydown(KEY_6);
	k.eight = keydown(KEY_8);
	k.two = keydown(KEY_2);
	k.five = keydown(KEY_5);
	k.f1 = keydown(KEY_F1);
	k.f2 = keydown(KEY_F2);
	k.f3 = keydown(KEY_F3);
	k.f4 = keydown(KEY_F4);
	k.f5 = keydown(KEY_F5);
	k.f6 = keydown(KEY_F6);
	k.optn = keydown(KEY_OPTN);
	k.exe = keydown(KEY_EXE);
	k.exit = keydown(KEY_EXIT);
	k.alpha = keydown(KEY_ALPHA);
	return cg50::actions_of(k);
}

// Wanderyn.res is read with the OS's filesystem, which gint reaches only from the OS's world.
// Each entry gets a block of its own from gint's allocator, so that the entries can sit in
// whichever of its RAM areas have room.
namespace {
const char pack_path[] = "/Wanderyn.res";
uint8_t * index_ = nullptr;
bool index_read = false;

int read_index() {
	int fd = open(pack_path, O_RDONLY);
	if (fd < 0)
		return 0;
	resources::header h;
	if (read(fd, &h, sizeof h) == static_cast<int>(sizeof h) && h.magic == resources::magic && h.count < 256) {
		const uint32_t n = resources::index_size(h);
		index_ = static_cast<uint8_t *>(kmalloc(n, nullptr));
		if (index_ && (lseek(fd, 0, SEEK_SET) != 0 || read(fd, index_, n) != static_cast<int>(n))) {
			kfree(index_);
			index_ = nullptr;
		}
	}
	close(fd);
	return 0;
}

const resources::entry * want_;
uint8_t * got_;

int read_entry() {
	int fd = open(pack_path, O_RDONLY);
	if (fd < 0)
		return 0;
	got_ = static_cast<uint8_t *>(kmalloc(want_->size, nullptr));
	if (got_ && (lseek(fd, want_->offset, SEEK_SET) != static_cast<off_t>(want_->offset) ||
	                read(fd, got_, want_->size) != static_cast<int>(want_->size))) {
		kfree(got_);
		got_ = nullptr;
	}
	close(fd);
	return 0;
}
} // namespace

const uint8_t * resource_index() {
	if (!index_read) {
		index_read = true;
		gint_world_switch(GINT_CALL(read_index));
	}
	return index_;
}

const uint8_t * load_resource(const resources::entry & e) {
	want_ = &e;
	got_ = nullptr;
	gint_world_switch(GINT_CALL(read_entry));
	return got_;
}

void free_resource(const uint8_t * data) { kfree(const_cast<uint8_t *>(data)); }

uint32_t free_ram() {
	static const char * const arenas[] = { "_uram", "_ostk" };
	uint32_t n = 0;
	for (const char * name : arenas)
		if (kmalloc_arena_t * a = kmalloc_get_arena(name))
			if (const kmalloc_gint_stats_t * st = kmalloc_get_gint_stats(a))
				n += st->free_memory;
	return n;
}

namespace {
int start_speed = CLOCK_SPEED_UNKNOWN; // the clock the add-in started at, to leave it so
}

void fast_clock(bool on) {
	if (start_speed == CLOCK_SPEED_UNKNOWN)
		start_speed = clock_get_speed();
	const int want = on ? CLOCK_SPEED_F4 : start_speed;
	if (want != CLOCK_SPEED_UNKNOWN)
		clock_set_speed(want);
}

int clock_mhz() { return (clock_freq()->Iphi_f + 500000) / 1000000; }

// The clock: a TMU that counts down from 0xffffffff at Pphi / 4 and wraps, which is what gint's
// profiler (<gint/prof.h>, only on gint's dev branch) does. Negated, it counts up.
namespace {
volatile uint32_t * tcnt = nullptr;
int timer = -1;
uint32_t zero = 0;

int keep_going() { return TIMER_CONTINUE; }

void clock_start() {
	// TMU 0 to 2 can take the full 32-bit constant; the others can't.
	for (int t = 2; t >= 0 && timer < 0; t--)
		timer = timer_configure(t | TIMER_Pphi_4, 0xffffffff, GINT_CALL(keep_going));
	if (timer < 0)
		return;
	tcnt = &SH7305_TMU.TMU[timer].TCNT;
	timer_start(timer);
}

void clock_stop() {
	if (timer >= 0)
		timer_stop(timer);
	timer = -1;
}
} // namespace

uint32_t ticks() { return ~*(tcnt ? tcnt : &zero); }

uint32_t ticks_to_us(uint32_t t) {
	return uint32_t(uint64_t(t) * 4 * 1000000 / clock_freq()->Pphi_f);
}

} // namespace platform

int main() {
	// Left with EXIT, the add-in goes to the main menu by gint_osmenu() rather than ending: the OS
	// would otherwise *resume* an add-in that has ended when it is chosen again, which shows its
	// last screen and ends again at once, until another add-in has run. Chosen again, it starts
	// over from its entry point.
	gint_setrestart(1);
	platform::clock_start();
	if (!game::init({ island_blob, island_hulls }, { cathedral_blob, cathedral_hulls })) {
		dclear(C_BLACK);
		dtext(4, 4, C_WHITE, "Wanderyn: the map blob was rejected.");
		dtext(4, 20, C_WHITE, "Was it converted with --big-endian?");
		dupdate();
		getkey();
		platform::fast_clock(false);
		platform::clock_stop();
		return 1;
	}
	while (game::frame()) {
	}
	platform::fast_clock(false); // as the calculator had it
	platform::clock_stop();
	return 1;
}
