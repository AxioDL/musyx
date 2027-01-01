#include "musyx/hardware.h"
#if MUSY_TARGET == MUSY_TARGET_PC_DSP
#include "hw_pcdsp_internal.h"
#include "musyx/sal.h"
#endif
#if MUSY_TARGET != MUSY_TARGET_DOLPHIN
#include <stdlib.h>
#endif

void *salMalloc(size_t len) {
#if MUSY_TARGET != MUSY_TARGET_DOLPHIN
  if (!salHooks.malloc)
    return malloc(len);
#endif
  return salHooks.malloc(len);
}

#if MUSY_VERSION >= MUSY_VERSION_CHECK(2, 0, 2)
#if MUSY_TARGET == MUSY_TARGET_PC_DSP
// The buffers of the DSP need addresses for it.
void *salMallocPhysical(size_t len) {
  void *ptr = salHooks.mallocPhysical ? salHooks.mallocPhysical(len) : malloc(len);
  if (ptr && !dspMemMap(ptr, len)) {
    salFree(ptr);
    ptr = NULL;
  }
  return ptr;
}
#else
void *salMallocPhysical(size_t len) { return salHooks.mallocPhysical(len); }
#endif
#endif

void salFree(void *addr) {
#if MUSY_TARGET == MUSY_TARGET_PC_DSP
  dspMemUnmap(addr);
#endif
#if MUSY_TARGET != MUSY_TARGET_DOLPHIN
  if (!salHooks.free) {
    free(addr);
    return;
  }
#endif
  salHooks.free(addr);
}
