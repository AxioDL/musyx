// Replacement of the audio RAM: one block of the main memory. Addresses in it start at 0.

#include <stdlib.h>
#include <string.h>

#include "musyx/aramdma.h"
#include "musyx/musyx.h"
#include "musyx/synthdata.h"

#define ARAM_GUARD_BYTES 8 // free memory before the block
#define ARAM_ZERO_BYTES 0x100

u8 *aramBase; // the block of main memory that replaces the audio RAM
u32 aramSize;

void aramInit(unsigned long length) {
  if (length != 0) {
    aramBase = (u8 *)malloc(length + ARAM_GUARD_BYTES);
    if (aramBase != NULL) {
      aramBase += ARAM_GUARD_BYTES;
      memset(aramBase, 0, ARAM_ZERO_BYTES);
      aramSize = length;
    }
  }
}

void aramExit() {
  if (aramBase != NULL) {
    free(aramBase - ARAM_GUARD_BYTES);
    aramBase = NULL;
  }
}

unsigned long aramGetZeroBuffer() { return 0; }

u32 aramGetFirstUserAddress() { return ARAM_ZERO_BYTES; }

u32 aramGetUserBytes(u32 totalBytes) { return totalBytes - ARAM_ZERO_BYTES; }

u32 aramGetAvailableBytes(ARAMInfo *ai) { return ai->aramTop - ai->aramWrite; }

// Copies a sample behind the others, returns its address or -1 without space
void *aramStoreData(void *src, unsigned long len, ARAMInfo *ai) {
  u32 addr;

  if (ai->aramWrite + len <= ai->aramTop) {
    addr = ai->aramWrite - ai->aramBase + ARAM_ZERO_BYTES;
    memcpy(aramBase + ai->aramWrite, src, len);
    ai->aramWrite += len;
    return (void *)(size_t)addr;
  }
  return (void *)-1;
}

// Removes a sample and closes the gap
void aramRemoveData(void *aram, unsigned long len, ARAMInfo *ai) {
  u8 *dest = aramBase + (size_t)aram;
  u8 *src = dest + len;

  if (src != aramBase + ai->aramWrite) {
    memmove(dest, src, ai->aramWrite - (src - aramBase));
    dataMoveSamples((void *)(size_t)(src - aramBase), -(s32)len);
  }
  ai->aramWrite -= len;
}

// The PC version has no streams.
size_t aramGetStreamBufferAddress(u8 id, size_t *len) {
  if (len != NULL) {
    *len = 0;
  }
  return 0;
}

u8 aramAllocateStreamBuffer(u32 len) { return 0xff; }

void aramFreeStreamBuffer(u8 id) {}

void aramUploadData(void *mram, size_t aram, u32 len, u32 highPrio, void (*callback)(size_t),
                    MUSY_HOST_USER user) {}

// All copies are finished at once.
void aramSetUploadCallback(ARAMUploadCallback callback, unsigned long chunckSize) {}

void aramSyncTransferQueue() {}
