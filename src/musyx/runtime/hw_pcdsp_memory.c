// Virtual 32-bit addresses for the memory of the DSP: every buffer that it uses gets a range.

#include "hw_pcdsp_internal.h"

#include <stdlib.h>

#define DSP_MEM_START 0x1000 // low addresses stay invalid, so that 0 can stand for NULL
#define DSP_MEM_ALIGN 32
#define DSP_MEM_END 0xFFFFFFE0

typedef struct DSP_RANGE {
  u8 *base;
  u32 addr;
  u32 size;
} DSP_RANGE;

// Sorted by address
static DSP_RANGE *ranges;
static u32 numRanges;
static u32 maxRanges;

bool dspMemMap(void *ptr, size_t size) {
  DSP_RANGE *grown;
  u32 addr;
  u32 i;
  u32 j;

  if (ptr == NULL || size == 0 || size > DSP_MEM_END - DSP_MEM_START) {
    return FALSE;
  }
  if (numRanges == maxRanges) {
    grown = (DSP_RANGE *)realloc(ranges, (maxRanges + 64) * sizeof(DSP_RANGE));
    if (grown == NULL) {
      return FALSE;
    }
    ranges = grown;
    maxRanges += 64;
  }

  // The first gap that is large enough
  addr = DSP_MEM_START;
  for (i = 0; i < numRanges; ++i) {
    if (ranges[i].addr - addr >= size) {
      break;
    }
    addr = (ranges[i].addr + ranges[i].size + DSP_MEM_ALIGN - 1) & ~(u32)(DSP_MEM_ALIGN - 1);
  }
  if (addr < DSP_MEM_START || size > DSP_MEM_END - addr) {
    return FALSE;
  }
  for (j = numRanges; j > i; --j) {
    ranges[j] = ranges[j - 1];
  }
  ranges[i].base = (u8 *)ptr;
  ranges[i].addr = addr;
  ranges[i].size = (u32)size;
  ++numRanges;
  return TRUE;
}

void dspMemUnmap(void *ptr) {
  u32 i;

  for (i = 0; i < numRanges; ++i) {
    if (ranges[i].base == (u8 *)ptr) {
      break;
    }
  }
  if (i == numRanges) {
    return;
  }
  --numRanges;
  for (; i < numRanges; ++i) {
    ranges[i] = ranges[i + 1];
  }
  if (numRanges == 0) {
    free(ranges);
    ranges = NULL;
    maxRanges = 0;
  }
}

u32 dspMemAddr(const void *ptr) {
  size_t address = (size_t)ptr;
  u32 i;

  for (i = 0; i < numRanges; ++i) {
    if (address >= (size_t)ranges[i].base && address - (size_t)ranges[i].base < ranges[i].size) {
      return ranges[i].addr + (u32)(address - (size_t)ranges[i].base);
    }
  }
  return 0;
}

void *dspMemPtr(u32 addr) {
  u32 low = 0;
  u32 high = numRanges;
  u32 mid;

  while (low < high) {
    mid = (low + high) / 2;
    if (addr < ranges[mid].addr) {
      high = mid;
    } else if (addr - ranges[mid].addr >= ranges[mid].size) {
      low = mid + 1;
    } else {
      return ranges[mid].base + (addr - ranges[mid].addr);
    }
  }
  return NULL;
}
