#include "musyx/platform.h"
#include <string.h>

#if MUSY_TARGET == MUSY_TARGET_DOLPHIN

#include "dolphin/ai.h"
#include "dolphin/base/PPCArch.h"
#include "dolphin/dsp.h"
#include "musyx/assert.h"
#include "musyx/dsp_import.h"
#include "musyx/hardware.h"
#include "musyx/aramdma.h"
#include "musyx/sal.h"

ATTRIBUTE_ALIGN_DECL(8, static DSPTaskInfo dsp_task);
ATTRIBUTE_ALIGN_DECL(32, static u16 dram_image[4096]);

#if MUSY_VERSION < MUSY_VERSION_CHECK(2, 0, 0) || MUSY_VERSION >= MUSY_VERSION_CHECK(2, 0, 2)
u8 *aramBase;
u32 aramSize;
static SND_SOME_CALLBACK userCallback;
u8 salAIBufferIndex;
static void *salAIBufferBase;
static volatile bool salDspIsDone;
static volatile bool salLogicIsWaiting;
static volatile bool salLogicActive;
static volatile OSTick salLastTick;
static volatile bool salDspInitIsDone;
#if MUSY_VERSION >= MUSY_VERSION_CHECK(2, 0, 2)
static OSThreadQueue salWaitForDSPThreadQueue;
#endif
static volatile u16 hwIrqLevel;
static volatile u32 oldState;
#else
static volatile u32 oldState = 0;
static volatile u16 hwIrqLevel = 0;
static volatile bool salDspInitIsDone = 0;
static volatile OSTick salLastTick = 0;
static volatile bool salLogicActive = 0;
static volatile bool salLogicIsWaiting = 0;
static volatile bool salDspIsDone = 0;
static void *salAIBufferBase = NULL;
u8 salAIBufferIndex = 0;
static SND_SOME_CALLBACK userCallback = NULL;
#endif

#define DMA_BUFFER_LEN 0x280

u32 salGetStartDelay();

static inline void callUserCallback() {
  if (salLogicActive) {
    return;
  }
  salLogicActive = 1;
  OSEnableInterrupts();

  userCallback();
  OSDisableInterrupts();

  salLogicActive = 0;
}

static void salCallback() {
  salAIBufferIndex = (salAIBufferIndex + 1) % 4;
  AIInitDMA(OSCachedToPhysical(salAIBufferBase) + (salAIBufferIndex * DMA_BUFFER_LEN),
            DMA_BUFFER_LEN);
  salLastTick = OSGetTick();

  if (salDspIsDone) {
    callUserCallback();
  } else {
    salLogicIsWaiting = 1;
  }
}

static void dspInitCallback(void *task) {
  salDspIsDone = TRUE;
  salDspInitIsDone = TRUE;
}

static void dspResumeCallback(void *task) {
  salDspIsDone = TRUE;
  if (salLogicIsWaiting) {
    salLogicIsWaiting = FALSE;
    callUserCallback();
  }
}

#if MUSY_VERSION >= MUSY_VERSION_CHECK(2, 0, 2) //
static void dspDoneCallback(void *task) { OSWakeupThread(&salWaitForDSPThreadQueue); }
#endif

#if MUSY_VERSION <= MUSY_VERSION_CHECK(2, 0, 1) //
#define SAL_MALLOC salMalloc
#else
#define SAL_MALLOC salMallocPhysical
#endif

bool salInitAi(SND_SOME_CALLBACK callback, u32 unk, u32 *outFreq) {
  if ((salAIBufferBase = SAL_MALLOC(DMA_BUFFER_LEN * 4)) != NULL) {
    memset(salAIBufferBase, 0, DMA_BUFFER_LEN * 4);
    DCFlushRange(salAIBufferBase, DMA_BUFFER_LEN * 4);
    salAIBufferIndex = TRUE;
    salLogicIsWaiting = FALSE;
    salDspIsDone = TRUE;
    salLogicActive = FALSE;
    userCallback = callback;
    AIRegisterDMACallback(salCallback);
    AIInitDMA(OSCachedToPhysical(salAIBufferBase) + (salAIBufferIndex * 0x280), 0x280);
    synthInfo.numSamples = 0x20;
    *outFreq = 32000;
    MUSY_DEBUG("MusyX AI interface initialized.\n");
    return TRUE;
  }

  return FALSE;
}

bool salStartAi() { AIStartDMA(); }

bool salExitAi() {
  AIRegisterDMACallback(NULL);
  AIStopDMA();
  salFree(salAIBufferBase);
  return TRUE;
}

void *salAiGetDest() {
  u8 index; // r31
  index = (salAIBufferIndex + 2) % 4;
  return (void *)((u8 *)salAIBufferBase + index * DMA_BUFFER_LEN);
}

bool salInitDsp(u32 flags) {
  u8 _[8];
  dsp_task.iram_mmem_addr = (u16 *)dspSlave;
  dsp_task.iram_length = dspSlaveLength;
  dsp_task.iram_addr = 0;
  dsp_task.dram_mmem_addr = (u16 *)dram_image;
  dsp_task.dram_length = 0x2000;
  dsp_task.dram_addr = 0;
  dsp_task.dsp_init_vector = 0x10;
  dsp_task.dsp_resume_vector = 0x30;
  dsp_task.init_cb = dspInitCallback;
  dsp_task.res_cb = dspResumeCallback;
#if MUSY_VERSION <= MUSY_VERSION_CHECK(2, 0, 1) //
  dsp_task.done_cb = NULL;
#else
  dsp_task.done_cb = dspDoneCallback;
#endif
  dsp_task.req_cb = NULL;
  dsp_task.priority = 0;
#if MUSY_VERSION >= MUSY_VERSION_CHECK(2, 0, 2) //
  OSInitThreadQueue(&salWaitForDSPThreadQueue);
#endif
  DSPInit();
  DSPAddTask(&dsp_task);
  salDspInitIsDone = FALSE;
  hwEnableIrq();
  while (!salDspInitIsDone)
    ;
  hwDisableIrq();
  return TRUE;
}

bool salExitDsp() {
#if MUSY_VERSION <= MUSY_VERSION_CHECK(2, 0, 1) //
  DSPHalt();
  while (DSPGetDMAStatus())
    ;
  DSPReset();
#else
  int old = OSDisableInterrupts(); // r31
  DSPCancelTask(&dsp_task);
  OSSleepThread(&salWaitForDSPThreadQueue);
  OSRestoreInterrupts(old);
#endif

  return TRUE;
}

static void salStartDsp(u16 *cmdList) {
  salDspIsDone = FALSE;
  PPCSync();
  /* clang-format off */
  MUSY_ASSERT(((u32)cmdList & 0x1F)==0);
  /* clang-format on */
  DSPSendMailToDSP(dspCmdFirstSize | 0xbabe0000);

  while (DSPCheckMailToDSP())
    ;
  DSPSendMailToDSP((u32)cmdList);
  while (DSPCheckMailToDSP())
    ;
}

void salCtrlDsp(s16 *dest) {
  salBuildCommandList(dest, salGetStartDelay());
  salStartDsp(dspCmdList);
}

u32 salGetStartDelay() { return OSTicksToMicroseconds(OSGetTick() - salLastTick); }

void hwInitIrq() {
  oldState = OSDisableInterrupts();
  hwIrqLevel = 1;
}

void hwExitIrq() {}

void hwEnableIrq() {
  if (--hwIrqLevel == 0) {
    OSRestoreInterrupts(oldState);
  }
}

void hwDisableIrq() {
  if ((hwIrqLevel++) == 0) {
    oldState = OSDisableInterrupts();
  }
}

void hwIRQEnterCritical() { OSDisableInterrupts(); }

void hwIRQLeaveCritical() { OSEnableInterrupts(); }

#if MUSY_VERSION >= MUSY_VERSION_CHECK(2, 0, 0) && MUSY_VERSION < MUSY_VERSION_CHECK(2, 0, 2)
u32 aramSize = 0;
u8 *aramBase = NULL;
#endif
#endif
