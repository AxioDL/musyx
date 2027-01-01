#ifndef _MUSYX_DSPADDR
#define _MUSYX_DSPADDR

// Addresses for the DSP. Its command lists and parameter blocks hold them in two 16-bit words. They
// are the pointers themselves on the GameCube and the Wii. That is impossible with the 64-bit
// pointers of a PC, where the buffers of the DSP get virtual addresses: see hw_pcdsp_memory.c.

#include "musyx/platform.h"

#if MUSY_TARGET == MUSY_TARGET_PC_DSP
#include "musyx/musyx.h"

#define DSP_UINT size_t
// NULL is 0, and so is all memory that the DSP does not use. Both functions are for the thread that
// holds the lock of the library.
u32 dspMemAddr(const void* ptr);
void* dspMemPtr(u32 addr);

#define DSP_ADDR(ptr) dspMemAddr((const void*)(ptr))
#define DSP_ADDR_LO(ptr) (u16) dspMemAddr((const void*)(ptr))
#define DSP_PTR(hi, lo) dspMemPtr(((u32)(hi) << 16) | (u32)(lo))
// Sample addresses are offsets into the block that replaces the audio RAM.
#define DSP_SAMPLE_ADDR(addr) (u32)(size_t) addr

// There are no caches to keep in step.
#define DCFlushRange(addr, len)
#define DCFlushRangeNoSync(addr, len)
#define DCStoreRangeNoSync(addr, len)
#define __OSBusClock 162000000 // for the calculated load of the DSP
#else
#define DSP_UINT u32
#define DSP_ADDR(ptr) (u32) ptr
#define DSP_ADDR_LO(ptr) (u16) ptr
#define DSP_SAMPLE_ADDR(addr) (u32) addr
#endif

#endif // _MUSYX_DSPADDR
