// Sound on the GBA: the music and the soldiers' lines, recordings in the resource pack
// (resources.h's sound: signed 8-bit, one channel, 10512 a second), played as they are from the
// cartridge. The music is Direct Sound A and the lines Direct Sound B, each fed its FIFO by a
// DMA channel (1 and 2) from the recording itself, at timer 0's rate: nothing is mixed, and the CPU
// does nothing for it but a few instructions at each vertical blank, in an interrupt, which counts
// the samples played and stops a recording at its end (each is followed by silence, so the DMA's
// reading on a little does no harm). While a line plays the music is at half its volume.
//
// 10512 a second is 176 samples a frame exactly (1596 CPU cycles a sample): the interrupt counts
// whole frames.
#pragma once

namespace gba_sound {

// Sound on, and the vertical blank's interrupt: at start-up, before the game.
void init();
// platform.h's play_music and play_voice.
void play_music(const char * name);
void play_voice(const char * name);

} // namespace gba_sound
