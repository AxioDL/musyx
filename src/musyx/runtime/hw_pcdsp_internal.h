#ifndef _MUSYX_HW_PCDSP_INTERNAL
#define _MUSYX_HW_PCDSP_INTERNAL

#include "musyx/dspaddr.h"
#include "musyx/musyx.h"
#include "musyx/pc_dsp.h"

#define DSP_LIST_CHUNK 0x180 // size of a part of the command list in bytes

// Gives a buffer virtual 32-bit addresses. Returns FALSE without memory.
bool dspMemMap(void* ptr, size_t size);
// Ignores buffers without addresses
void dspMemUnmap(void* ptr);

// Resampling filter of the chorus: 128 phases with four taps in 1.15 format
extern const s32 rsmpTab12khz[128][4];

// Calculates the tables of the resampler
void dspEmuInit(void);

// Executes a command list
void dspEmuExecute(u16* list, u16 size);

// Calls the tick handler of the program
void salPCDspTick(void);

#endif // _MUSYX_HW_PCDSP_INTERNAL
