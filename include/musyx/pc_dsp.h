#ifndef _MUSYX_PC_DSP
#define _MUSYX_PC_DSP

// The DSP backend for the PC (MUSY_TARGET_PC_DSP). The library creates the same command lists as on
// the GameCube, and the DSP program is executed in C. This is how Factor 5's sound slave, the PC
// program that plays the sounds of SoundTool 2, works: it is meant for editors, which change
// macros, keymaps and samples while they are played.
//
// Differences to the software mixer (MUSY_TARGET_PC, see musyx/pc.h):
// - The output is always 48 kHz stereo, in blocks of 5 ms that the program asks for.
// - All data is in the byte order of the PC, and all samples are PCM16.
// - There is no sequencer and there are no streams: a program plays its songs with the tick
// handler.
// - Bugs of the library that an unfinished project can trigger are fixed.

#include "musyx/musyx.h"

#define SND_PC_DSP_FREQUENCY 48000
#define SND_PC_DSP_CHANNELS 2
#define SND_PC_DSP_BLOCK_FRAMES 240
#define SND_PC_DSP_BLOCK_SAMPLES (SND_PC_DSP_BLOCK_FRAMES * SND_PC_DSP_CHANNELS)

#ifdef __cplusplus
extern "C" {
#endif

// Calculates the next block. Can be called from any thread, one at a time.
void sndPCDspRender(s16* dest);

// Sets a function for work in time with the sound, NULL for none. It is called each millisecond of
// the output, with the library locked.
void sndPCDspSetTickHandler(void (*handler)(void));

// Returns how much of its time the DSP of a GameCube would need for the current sounds: 1 is all.
f32 sndPCDspGetLoad(void);

// Returns the number of voices that play sound effects or songs.
u8 sndGetActiveVoices(void);

#ifdef __cplusplus
}
#endif

#endif // _MUSYX_PC_DSP
