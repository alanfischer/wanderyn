// The GBA hardware the game uses: registers, the cycle counter, mGBA's debug log and the
// stack's high-water mark.
#pragma once
#include <stdint.h>

#define REG16(a) (*reinterpret_cast<volatile uint16_t *>(a))
#define REG_DISPCNT REG16(0x04000000)
#define REG_VCOUNT REG16(0x04000006)
#define REG_BG2PA REG16(0x04000020)
#define REG_BG2PD REG16(0x04000026)
#define REG_BG2Y (*reinterpret_cast<volatile int32_t *>(0x0400002C))
#define REG_TM2D REG16(0x04000108)
#define REG_TM2CNT REG16(0x0400010A)
#define REG_TM3D REG16(0x0400010C)
#define REG_TM3CNT REG16(0x0400010E)
#define REG_KEYINPUT REG16(0x04000130)
#define REG_IME REG16(0x04000208)
#define REG_WAITCNT REG16(0x04000204)
#define REG_DEBUG_ENABLE REG16(0x04FFF780)
#define REG_DEBUG_FLAGS REG16(0x04FFF700)
#define DEBUG_STRING (reinterpret_cast<volatile char *>(0x04FFF600))
#define PALETTE (reinterpret_cast<volatile uint16_t *>(0x05000000))
#define EWRAM_BSS __attribute__((section(".ewram_bss")))

namespace gba {

constexpr uint32_t cpu_hz = 16777216;

// The screen the vertical blank's interrupt (sound_gba.cpp's on_irq) shows next, if queued isn't
// -1: platform_gba.cpp's buffer `queued`, by its DISPCNT and BG2's reference row (Q8). shown is the
// buffer on the screen. Changed with the interrupt off.
struct screen_switch {
	uint16_t dispcnt;
	int32_t bg2y;
	int8_t queued, shown;
};
inline volatile screen_switch screens { 4 | 0x400, 0, -1, 0 };

// Cart timings: ROM 3/1 wait states with the prefetch buffer on, as carts run.
inline void set_cart_timing() { REG_WAITCNT = 0x4317; }

// Timers 2 and 3 cascaded into a 32-bit count of CPU cycles.
inline void start_cycle_counter() {
	REG_TM2CNT = 0;
	REG_TM3CNT = 0;
	REG_TM3CNT = 0x84; // count timer 2's overflows
	REG_TM2CNT = 0x80; // every cycle
}

inline uint32_t cycles() {
	uint32_t hi = REG_TM3D, lo = REG_TM2D, hi2 = REG_TM3D;
	if (hi != hi2)
		lo = REG_TM2D;
	return (hi2 << 16) | lo;
}

// mGBA's debug log: on real hardware (or another emulator) the enable doesn't answer, and log
// does nothing.
inline bool & log_enabled() {
	static bool on;
	return on;
}

inline void start_log() {
	REG_DEBUG_ENABLE = 0xC0DE;
	log_enabled() = REG_DEBUG_ENABLE == 0x1DEA;
}

inline void log(const char * s) {
	if (!log_enabled())
		return;
	int i = 0;
	for (; s[i] && i < 255; i++)
		DEBUG_STRING[i] = s[i];
	DEBUG_STRING[i] = 0;
	REG_DEBUG_FLAGS = 3 | 0x100; // info
}

// Stack high-water mark: the free IWRAM between .bss and the stack is painted at boot, and
// stack_used finds how much of the paint is gone.
extern "C" char __bss_end[];
constexpr uint32_t stack_top = 0x03007F00, paint_word = 0x5AC4C0DE;

inline uint32_t * stack_floor() {
	return reinterpret_cast<uint32_t *>((reinterpret_cast<uint32_t>(__bss_end) + 3) & ~3u);
}

inline void paint_stack() {
	uint32_t here = reinterpret_cast<uint32_t>(__builtin_frame_address(0)) - 64;
	for (uint32_t * p = stack_floor(); reinterpret_cast<uint32_t>(p) < here; p++)
		*p = paint_word;
}

inline uint32_t stack_size() { return stack_top - reinterpret_cast<uint32_t>(__bss_end); }

inline uint32_t stack_used() {
	uint32_t * p = stack_floor();
	while (reinterpret_cast<uint32_t>(p) < stack_top && *p == paint_word)
		p++;
	return stack_top - reinterpret_cast<uint32_t>(p);
}

// Calls fn with the stack at stack_top (crt0.s), and puts it back after.
extern "C" void gba_call_on_stack(void (*fn)(), void * stack_top);

} // namespace gba
