// The fx-CG50 side, on gint (the fxSDK's kernel): its VRAM and dupdate(), its keyboard, and a
// TMU through gint's profiler for the clock. Built by CMakeLists.txt, with `fxsdk build-cg`.
#include <gint/clock.h>
#include <gint/display.h>
#include <gint/gint.h>
#include <gint/keyboard.h>
#include <gint/kmalloc.h>
#include <gint/prof.h>

#include <fcntl.h>
#include <unistd.h>

#include "demo.h"
#include "platform.h"

// mapdata.S: the island and the cathedral and their hulls, --big-endian.
extern "C" const uint8_t island_blob[], island_hulls[], cathedral_blob[], cathedral_hulls[];

namespace platform {

uint16_t * vram() { return gint_vram; }

void present() { dupdate(); }

uint32_t keys() {
	clearevents(); // brings keydown() up to date
	uint32_t k = 0;
	if (keydown(KEY_UP))
		k |= key_up;
	if (keydown(KEY_DOWN))
		k |= key_down;
	if (keydown(KEY_LEFT))
		k |= key_left;
	if (keydown(KEY_RIGHT))
		k |= key_right;
	if (keydown(KEY_SHIFT))
		k |= key_shift;
	if (keydown(KEY_4))
		k |= key_strafe_l;
	if (keydown(KEY_6))
		k |= key_strafe_r;
	if (keydown(KEY_8))
		k |= key_rise;
	if (keydown(KEY_2))
		k |= key_sink;
	if (keydown(KEY_F1))
		k |= key_view1;
	if (keydown(KEY_F2))
		k |= key_view2;
	if (keydown(KEY_F3))
		k |= key_view3;
	if (keydown(KEY_EXE))
		k |= key_next;
	if (keydown(KEY_EXIT))
		k |= key_exit;
	if (keydown(KEY_F4))
		k |= key_mode;
	if (keydown(KEY_F5))
		k |= key_view4;
	if (keydown(KEY_F6))
		k |= key_clock;
	if (keydown(KEY_OPTN))
		k |= key_light;
	if (keydown(KEY_ALPHA))
		k |= key_walk;
	if (keydown(KEY_5))
		k |= key_attack;
	if (keydown(KEY_MENU)) {
		gint_osmenu(); // the calculator's main menu; the demo carries on when it comes back
		clearevents();
		return 0;
	}
	return k;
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

// The profiler's TMU counts down from 0xffffffff at Pphi / 4: negated, it counts up.
uint32_t ticks() { return ~*prof_tcnt; }

uint32_t ticks_to_us(uint32_t t) {
	prof_t p = prof_make();
	p.elapsed = t;
	return prof_time(p);
}

} // namespace platform

int main() {
	prof_init();
	if (!demo::init({ island_blob, island_hulls }, { cathedral_blob, cathedral_hulls })) {
		dclear(C_BLACK);
		dtext(4, 4, C_WHITE, "Wanderyn: the map blob was rejected.");
		dtext(4, 20, C_WHITE, "Was it converted with --big-endian?");
		dupdate();
		getkey();
		platform::fast_clock(false);
		prof_quit();
		return 1;
	}
	while (demo::frame()) {
	}
	platform::fast_clock(false); // as the calculator had it
	prof_quit();
	return 1;
}
