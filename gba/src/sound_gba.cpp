// See sound_gba.h.
#include "sound_gba.h"

#include <string.h>

#include "gba.h"
#include "platform.h"
#include "resources.h"

namespace gba_sound {

namespace {

constexpr uint32_t rate = 10512;
constexpr int32_t per_frame = 176; // samples a frame: 280896 cycles a frame / 1596 a sample

#define REG32(a) (*reinterpret_cast<volatile uint32_t *>(a))
#define REG_DISPSTAT REG16(0x04000004)
#define REG_SOUNDCNT_L REG16(0x04000080)
#define REG_SOUNDCNT_H REG16(0x04000082)
#define REG_SOUNDCNT_X REG16(0x04000084)
#define REG_FIFO_A 0x040000A0
#define REG_FIFO_B 0x040000A4
#define REG_TM0D REG16(0x04000100)
#define REG_TM0CNT REG16(0x04000102)
#define REG_IE REG16(0x04000200)
#define REG_IF REG16(0x04000202)
#define BIOS_IRQ_FLAGS REG16(0x03007FF8)
#define BIOS_IRQ_HANDLER REG32(0x03007FFC)

// SOUNDCNT_H: Direct Sound A and B at full volume, both to both sides, both on timer 0.
constexpr uint16_t a_full = 1 << 2, b_full = 1 << 3, a_out = 3 << 8, b_out = 3 << 12;
constexpr uint16_t a_reset = 1 << 11, b_reset = 1 << 15;
// A DMA channel feeding a FIFO: on, when the FIFO asks (start 3), 32 bits, repeating, to one place.
constexpr uint16_t dma_fifo = 0xB640;

// A stream: its DMA channel's registers, its FIFO and its reset bit; and the samples left to play.
struct stream {
	uint32_t dma; // the DMA channel's source register
	uint32_t fifo;
	uint16_t reset;
	volatile int32_t left; // samples; 0: stopped
	const resources::sound * now;
};
stream music { 0x040000BC, REG_FIFO_A, a_reset, 0, nullptr }; // DMA 1
stream voice { 0x040000C8, REG_FIFO_B, b_reset, 0, nullptr }; // DMA 2

uint16_t mix() { return static_cast<uint16_t>(a_out | b_out | b_full | (voice.left ? 0 : a_full)); }

void stop(stream & s) {
	REG16(s.dma + 10) = 0; // the DMA off
	s.left = 0;
	REG_SOUNDCNT_H = static_cast<uint16_t>(mix() | s.reset); // what is queued goes: silence
}

void start(stream & s, const resources::sound * snd) {
	REG_IME = 0;
	stop(s);
	s.now = snd;
	if (snd) {
		REG32(s.dma) = reinterpret_cast<uint32_t>(snd->samples());
		REG32(s.dma + 4) = s.fifo;
		REG16(s.dma + 10) = dma_fifo;
		s.left = static_cast<int32_t>(snd->length);
	}
	REG_SOUNDCNT_H = mix();
	REG_IME = 1;
}

// The vertical blank: the screen queued shown (gba::screens), and a frame's samples played of each
// stream; one played out stops. ARM (the BIOS calls it so), in the cartridge, on the BIOS's small
// IRQ stack: it calls nothing.
__attribute__((target("arm"), noinline)) void on_irq() {
	const uint16_t flags = REG_IF;
	const int queued = gba::screens.queued;
	if (queued >= 0) {
		REG_DISPCNT = gba::screens.dispcnt;
		REG_BG2Y = gba::screens.bg2y;
		gba::screens.shown = static_cast<int8_t>(queued);
		gba::screens.queued = -1;
	}
	bool changed = false;
	stream * const all[2] = { &music, &voice };
	for (stream * s : all)
		if (s->left > 0) {
			s->left -= per_frame;
			if (s->left <= 0) {
				REG16(s->dma + 10) = 0;
				s->left = 0;
				changed = true;
			}
		}
	if (changed) // mix(), written out: this is ARM, which can't call the Thumb mix()
		REG_SOUNDCNT_H = static_cast<uint16_t>(a_out | b_out | b_full | (voice.left ? 0 : a_full));
	REG_IF = flags; // acknowledged
	BIOS_IRQ_FLAGS |= flags;
}

const resources::sound * find(const char * name) {
	if (!name)
		return nullptr;
	int n = 0;
	const resources::entry * e = resources::entries(platform::resource_index(), n);
	for (int i = 0; i < n; i++)
		if (e[i].kind == resources::kind_sound && strncmp(e[i].name, name, sizeof e[i].name) == 0) {
			const auto * s = reinterpret_cast<const resources::sound *>(platform::resource_index() + e[i].offset);
			return s->rate == rate ? s : nullptr;
		}
	return nullptr;
}

} // namespace

void init() {
	REG_SOUNDCNT_X = 0x80; // the sound on
	REG_SOUNDCNT_L = 0; // the four old channels silent
	REG_SOUNDCNT_H = static_cast<uint16_t>(mix() | a_reset | b_reset);
	REG_TM0CNT = 0;
	REG_TM0D = static_cast<uint16_t>(65536 - gba::cpu_hz / rate); // 1596 cycles a sample
	REG_TM0CNT = 0x80;
	BIOS_IRQ_HANDLER = reinterpret_cast<uint32_t>(&on_irq);
	REG_DISPSTAT = static_cast<uint16_t>(REG_DISPSTAT | 1 << 3); // the vertical blank's interrupt
	REG_IE = 1;
	REG_IME = 1;
}

void play_music(const char * name) {
	const resources::sound * s = find(name);
	if (s && s == music.now && music.left)
		return; // already playing
	start(music, s);
}

void play_voice(const char * name) { start(voice, find(name)); }

} // namespace gba_sound
