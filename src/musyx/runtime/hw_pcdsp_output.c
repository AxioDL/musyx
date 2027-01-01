// Output of the DSP backend: executes the command lists and passes the blocks to the program. The
// PC version has a thread for the DSP and one for DirectSound here.

#include "hw_pcdsp_internal.h"

#include <string.h>

#include "musyx/dspvoice.h"
#include "musyx/hardware.h"
#include "musyx/sal.h"
#include "musyx/synth.h"

#ifdef _WIN32
#define WIN32_LEAN_AND_MEAN
#include <windows.h>
#else
#include <pthread.h>
#endif

#define OUTPUT_BITS 16
#define TICKS_PER_BLOCK 5

static SND_SOME_CALLBACK tick;
static void (*tickHandler)(void);
static s16 *outputBuffer; // of the DSP

bool salInitAi(SND_SOME_CALLBACK callback, u32 flags, u32 *outFreq) {
  outputBuffer = (s16 *)salMallocPhysical(SND_PC_DSP_BLOCK_SAMPLES * sizeof(s16));
  if (outputBuffer == NULL) {
    return FALSE;
  }
  memset(outputBuffer, 0, SND_PC_DSP_BLOCK_SAMPLES * sizeof(s16));
  tick = callback;
  *outFreq = SND_PC_DSP_FREQUENCY;
  return TRUE;
}

bool salStartAi() { return TRUE; }

bool salExitAi() {
  tick = NULL;
  salFree(outputBuffer);
  outputBuffer = NULL;
  return TRUE;
}

void *salAiGetDest() { return outputBuffer; }

bool salInitDsp(u32 flags) {
  dspEmuInit();
  synthInfo.numSamples = (SND_PC_DSP_FREQUENCY / 1000) & ~15;
  synthInfo.pbInfo.frq = SND_PC_DSP_FREQUENCY;
  synthInfo.pbInfo.bits = OUTPUT_BITS;
  synthInfo.pbInfo.stereo = TRUE;
  strcpy((char *)synthInfo.pbInfo.versionText, "MusyX 2.0.3");
  synthInfo.pbInfo.deviceName[0] = 0;
  return TRUE;
}

bool salExitDsp() { return TRUE; }

void salCtrlDsp(s16 *dest) {
  salBuildCommandList(dest, 0);
  dspEmuExecute(dspCmdList, DSP_LIST_CHUNK);
}

void sndPCDspSetTickHandler(void (*handler)(void)) { tickHandler = handler; }

void salPCDspTick(void) {
  if (tickHandler != NULL) {
    tickHandler();
  }
}

void sndPCDspRender(s16 *dest) {
  u32 i;

  hwDisableIrq();
  if (tick == NULL || !sndActive) {
    memset(dest, 0, SND_PC_DSP_BLOCK_SAMPLES * sizeof(s16));
  } else {
    for (i = 0; i < TICKS_PER_BLOCK; ++i) {
      tick();
    }
    memcpy(dest, outputBuffer, SND_PC_DSP_BLOCK_SAMPLES * sizeof(s16));
  }
  hwEnableIrq();
}

// Replacement of the interrupt lock of the GameCube: a lock that a thread can take more than once.
// The PC version counts without looking at the thread, so a second thread can get it as well.
#ifdef _WIN32
static CRITICAL_SECTION irqLock;
static INIT_ONCE irqLockOnce = INIT_ONCE_STATIC_INIT;

static BOOL CALLBACK CreateIrqLock(PINIT_ONCE once, PVOID param, PVOID *context) {
  InitializeCriticalSection(&irqLock);
  return TRUE;
}

void hwDisableIrq() {
  InitOnceExecuteOnce(&irqLockOnce, CreateIrqLock, NULL, NULL);
  EnterCriticalSection(&irqLock);
}

void hwEnableIrq() { LeaveCriticalSection(&irqLock); }
#else
static pthread_mutex_t irqLock;
static pthread_once_t irqLockOnce = PTHREAD_ONCE_INIT;

static void CreateIrqLock(void) {
  pthread_mutexattr_t attr;

  pthread_mutexattr_init(&attr);
  pthread_mutexattr_settype(&attr, PTHREAD_MUTEX_RECURSIVE);
  pthread_mutex_init(&irqLock, &attr);
  pthread_mutexattr_destroy(&attr);
}

void hwDisableIrq() {
  pthread_once(&irqLockOnce, CreateIrqLock);
  pthread_mutex_lock(&irqLock);
}

void hwEnableIrq() { pthread_mutex_unlock(&irqLock); }
#endif

// The lock is taken until hwInit has finished.
void hwInitIrq() { hwDisableIrq(); }
void hwExitIrq() {}

void hwIRQEnterCritical() { hwDisableIrq(); }
void hwIRQLeaveCritical() { hwEnableIrq(); }
