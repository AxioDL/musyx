#include "musyx/platform.h"

#if MUSY_TARGET == MUSY_TARGET_PC_DSP
#include "hw_pcdsp_internal.h"
#endif
#if MUSY_TARGET == MUSY_TARGET_DOLPHIN
#include "dolphin/os/OSCache.h"
#endif

#include "float.h"
#include "math.h"
#include "musyx/aramdma.h"
#include "musyx/hardware.h"
#include "musyx/musyx.h"
#include "musyx/synth_dbtab.h"
#include "musyx/vsamples.h"
#include "musyx/dspaddr.h"
#if MUSY_TARGET == MUSY_TARGET_PC
#include "hw_pc_decode.h"
#include <string.h>
#endif
#include "musyx/assert.h"
#include "musyx/s3d.h"
#include "musyx/sal.h"
#include "musyx/seq.h"
#include "musyx/snd.h"
#include "musyx/stream.h"
#include "musyx/synth.h"
#if MUSY_TARGET == MUSY_TARGET_DOLPHIN && MUSY_VERSION < MUSY_VERSION_CHECK(1, 5, 1) &&            \
    defined(MUSY_BUILD_DEBUG)
#include "musyx/profile.h"
#endif

#ifndef M_PI
#define M_PI 3.14159265358979323846
#endif
#if MUSY_TARGET == MUSY_TARGET_PC
#include "musyx/pc.h"
#endif

#if MUSY_VERSION >= MUSY_VERSION_CHECK(2, 0, 0)
// The 2.x libraries were built from an upper-case HARDWARE.C (seen in the debug assert messages)
#undef MUSY_FILE
#define MUSY_FILE "HARDWARE.C"
#endif

static volatile const u16 itdOffTab[128] = {
    0,  0,  0,  0,  0,  0,  0,  0,  0,  0,  0,  1,  1,  1,  1,  1,  1,  1,  2,  2,  2,  2,
    2,  3,  3,  3,  3,  3,  4,  4,  4,  4,  5,  5,  5,  6,  6,  6,  7,  7,  7,  8,  8,  8,
    9,  9,  9,  10, 10, 10, 11, 11, 12, 12, 12, 13, 13, 13, 14, 14, 15, 15, 15, 16, 16, 17,
    17, 17, 18, 18, 19, 19, 19, 20, 20, 20, 21, 21, 22, 22, 22, 23, 23, 23, 24, 24, 24, 25,
    25, 25, 26, 26, 26, 27, 27, 27, 28, 28, 28, 28, 29, 29, 29, 29, 29, 30, 30, 30, 30, 30,
    31, 31, 31, 31, 31, 31, 31, 32, 32, 32, 32, 32, 32, 32, 32, 32, 32, 32,
};

#if MUSY_TARGET == MUSY_TARGET_DOLPHIN && MUSY_VERSION < MUSY_VERSION_CHECK(1, 5, 1) &&            \
    defined(MUSY_BUILD_DEBUG)
// 1.5 Patch 1 (note 31): the runtime no longer profiles itself with the Gekko performance counters
static SND_PROFILE_INFO prof;
#define PROF_START(d) sndProfStartPMC(&prof.d)
#define PROF_PAUSE(d) sndProfPausePMC(&prof.d)
#define PROF_STOP(d) sndProfStopPMC(&prof.d)
#else
#define PROF_START(d)
#define PROF_PAUSE(d)
#define PROF_STOP(d)
#endif

u8 salFrame;
u8 salAuxFrame;
u8 salNumVoices;
#if MUSY_VERSION >= MUSY_VERSION_CHECK(1, 5, 1)
u8 salMaxStudioNum;
#endif
#if MUSY_VERSION <= MUSY_VERSION_CHECK(2, 0, 1)
SND_HOOKS salHooks;
#else
SND_HOOKS_EX salHooks;
#endif
static u8 salTimeOffset;
void hwSetTimeOffset(u8 offset);

#if MUSY_TARGET == MUSY_TARGET_PC_DSP
static u8 salSubFrame;
// Called once a millisecond of the output. The PC version does one step of the synthesizer each
// time and executes the command list after the fifth one. It has no sequencer: the editor plays its
// songs with the tick handler.
static void snd_handle_irq() {
  u8 i;
  u8 v;
  if (sndActive == 0) {
    return;
  }

  streamCorrectLoops();
  hwSetTimeOffset(salSubFrame);
  salPCDspTick();
  synthHandle(256);
  if (++salSubFrame == 5) {
    salCtrlDsp((s16 *)salAiGetDest());
    salHandleAuxProcessing();
    salFrame ^= 1;
    salAuxFrame = (salAuxFrame + 1) % 3;
    salSubFrame = 0;
    for (v = 0; v < salNumVoices; ++v) {
      for (i = 0; i < 5; ++i) {
        dspVoice[v].changed[i] = 0;
      }
    }
  }
}
#else
static void snd_handle_irq() {
  u8 r; // r31
  u8 i; // r30
  u8 v; // r29
  if (sndActive == 0) {
    return;
  }

  streamCorrectLoops();
  hwIRQEnterCritical();
  PROF_START(dspCtrl);
  salCtrlDsp((s16 *)salAiGetDest());
  PROF_STOP(dspCtrl);
  hwIRQLeaveCritical();
#if MUSY_TARGET == MUSY_TARGET_DOLPHIN
  hwIRQEnterCritical();
  PROF_START(auxProcessing);
  salHandleAuxProcessing();
  PROF_STOP(auxProcessing);
  hwIRQLeaveCritical();
#endif
  hwIRQEnterCritical();
  salFrame ^= 1;
  salAuxFrame = (salAuxFrame + 1) % 3;

  for (v = 0; v < salNumVoices; ++v) {
    for (i = 0; i < 5; ++i) {
      dspVoice[v].changed[i] = 0;
    }
  }

  PROF_START(sequencer);
  PROF_PAUSE(sequencer);
  PROF_START(synthesizer);
  PROF_PAUSE(synthesizer);
  hwIRQLeaveCritical();
  for (r = 0; r < 5; ++r) {
    hwIRQEnterCritical();
    hwSetTimeOffset(r);
    PROF_START(sequencer);
    seqHandle(256);
    PROF_PAUSE(sequencer);
    PROF_START(synthesizer);
    synthHandle(256);
    PROF_PAUSE(synthesizer);
    hwIRQLeaveCritical();
  }

  PROF_STOP(sequencer);
  PROF_STOP(synthesizer);
  hwIRQEnterCritical();
#if MUSY_VERSION >= MUSY_VERSION_CHECK(1, 5, 1)
  hwSetTimeOffset(0);
#endif
  PROF_START(emitters);
  s3dHandle();
  PROF_STOP(emitters);
  hwIRQLeaveCritical();
  hwIRQEnterCritical();
  PROF_START(streaming);
  streamHandle();
  PROF_STOP(streaming);
  hwIRQLeaveCritical();
#if MUSY_VERSION >= MUSY_VERSION_CHECK(1, 5, 3)
  hwIRQEnterCritical();
  vsSampleUpdates();
  hwIRQLeaveCritical();
#endif
#if MUSY_TARGET == MUSY_TARGET_DOLPHIN && MUSY_VERSION < MUSY_VERSION_CHECK(1, 5, 1) &&            \
    defined(MUSY_BUILD_DEBUG)
  sndProfUpdateMisc(&prof);

  if (sndProfUserCallback) {
    sndProfUserCallback(&prof);
  }
#endif
}

#endif

#if MUSY_VERSION >= MUSY_VERSION_CHECK(1, 5, 1)
s32 hwInit(u32 *frq, u16 numVoices, u16 numStudios, u32 flags) {
#else
s32 hwInit(u32 *frq, u16 numVoices, u32 flags) {
#endif
  MUSY_DEBUG("Entering hwInit()\n\n");
#if MUSY_TARGET == MUSY_TARGET_DOLPHIN && MUSY_VERSION < MUSY_VERSION_CHECK(1, 5, 1) &&            \
    defined(MUSY_BUILD_DEBUG)
  sndProfResetPMC(&prof.dspCtrl);
  sndProfResetPMC(&prof.auxProcessing);
  sndProfResetPMC(&prof.sequencer);
  sndProfResetPMC(&prof.synthesizer);
  sndProfResetPMC(&prof.emitters);
  sndProfResetPMC(&prof.streaming);
  sndProfSetCallback(NULL);
#endif
  hwInitIrq();
  salFrame = 0;
  salAuxFrame = 0;
  salMessageCallback = NULL;
  if (salInitAi(snd_handle_irq, flags, frq) != 0) {
    MUSY_DEBUG("salInitAi() is done.\n\n");
#if MUSY_VERSION >= MUSY_VERSION_CHECK(1, 5, 1)
    if (salInitDspCtrl(numVoices, numStudios, (flags & 1) != 0) != 0) {
#else
    if (salInitDspCtrl(numVoices, (flags & 1) != 0) != 0) {
#endif
#if MUSY_VERSION >= MUSY_VERSION_CHECK(2, 0, 2) && MUSY_VERSION < MUSY_VERSION_CHECK(2, 0, 4)
      if (flags & 0x8) {
        hwEnableCompressor();
      }
#endif
      MUSY_DEBUG("salInitDspCtrl() is done.\n\n");
      if (salInitDsp(flags)) {
        MUSY_DEBUG("salInitDsp() is done.\n\n");
        hwEnableIrq();
        MUSY_DEBUG("Starting AI DMA...\n\n");
        salStartAi();
        MUSY_DEBUG("hwInit() done.\n\n");
        return 0;
      }
      MUSY_DEBUG("Could not initialize DSP.\n");
    } else {
      MUSY_DEBUG("Could not initialize DSP control logic.\n");
    }
  } else {
    MUSY_DEBUG("Could not initialize AI.\n");
  }
#if MUSY_TARGET == MUSY_TARGET_PC
  salExitDspCtrl();
  salExitAi();
  hwEnableIrq();
  hwExitIrq();
#endif
  return -1;
}

void hwExit() {
#if MUSY_TARGET == MUSY_TARGET_PC
  /* Join before acquiring the lock needed by the render worker. */
  sndPCStopAudio();
#endif
  hwDisableIrq();
  salExitDsp();
  salExitDspCtrl();
  salExitAi();
  hwEnableIrq();
  hwExitIrq();
}

void hwSetTimeOffset(u8 offset) { salTimeOffset = offset; }

u8 hwGetTimeOffset() { return salTimeOffset; }

u32 hwIsActive(u32 v) { return dspVoice[v].state != DSP_VOICE_STATE_INACTIVE; }
u32 hwGlobalActivity() { return 0; }

void hwSetMesgCallback(SND_MESSAGE_CALLBACK callback) { salMessageCallback = callback; }

void hwSetPriority(u32 v, u32 prio) { dspVoice[v].prio = prio; }

#if MUSY_VERSION >= MUSY_VERSION_CHECK(2, 0, 4)
void hwInitSamplePlayback(u32 v, u16 smpID, void *newsmp, u32 set_defadsr, u32 prio,
                          u32 callbackUserValue, u32 setSRC, u8 itdMode, u32 unused) {
#else
void hwInitSamplePlayback(u32 v, u16 smpID, void *newsmp, u32 set_defadsr, u32 prio,
                          u32 callbackUserValue, u32 setSRC, u8 itdMode) {
#endif
  unsigned char i;  // r30
  unsigned long bf; // r29
  bf = 0;
  for (i = 0; i <= salTimeOffset; ++i) {
    bf |= dspVoice[v].changed[i] & 0x20;
    dspVoice[v].changed[i] = 0;
  }

  dspVoice[v].changed[0] = bf;
  dspVoice[v].prio = prio;
  dspVoice[v].mesgCallBackUserValue = callbackUserValue;
  dspVoice[v].flags = 0;
  dspVoice[v].smp_id = smpID;
  dspVoice[v].smp_info = *(SAMPLE_INFO *)newsmp;

  if (set_defadsr != 0) {
    dspVoice[v].adsr.mode = ADSR_MODE_LINEAR;
    dspVoice[v].adsr.data.dls.aTime = 0;
    dspVoice[v].adsr.data.dls.dTime = 0;
    dspVoice[v].adsr.data.dls.sLevel = 0x7FFF;
    dspVoice[v].adsr.data.dls.rTime = 0;
  }

  dspVoice[v].lastUpdate.pitch = 0xff;
  dspVoice[v].lastUpdate.vol = 0xff;
  dspVoice[v].lastUpdate.volA = 0xff;
  dspVoice[v].lastUpdate.volB = 0xff;

  if (setSRC != 0) {
    hwSetSRCType(v, 0);
    hwSetPolyPhaseFilter(v, 1);
  }

  hwSetITDMode(v, itdMode);
}

#if MUSY_VERSION < MUSY_VERSION_CHECK(1, 5, 2)
// Fast release, replaced by hwBreak in 1.5 Patch 2 (note 48)
void hwRelease(u32 v) {
  switch (dspVoice[v].adsr.mode) {
  case ADSR_MODE_LINEAR:
    dspVoice[v].adsr.data.linear.rTime = 10;
    dspVoice[v].changed[salTimeOffset] |= 0x40;
    break;
  case ADSR_MODE_DLS:
    dspVoice[v].adsr.data.dls.rTime = 10;
    dspVoice[v].changed[salTimeOffset] |= 0x40;
    break;
  }
}
#endif

void hwBreak(s32 vid) {
#if MUSY_VERSION >= MUSY_VERSION_CHECK(1, 5, 2)
  if (dspVoice[vid].state == DSP_VOICE_STATE_STARTING && salTimeOffset == 0) {
    dspVoice[vid].startupBreak = 1;
  }
#endif

  dspVoice[vid].changed[salTimeOffset] |= 0x20;
}

void hwSetADSR(u32 v, void *_adsr, u8 mode) {
  u32 sl;                               // r29
  ADSR_INFO *adsr = (ADSR_INFO *)_adsr; // r30

  switch (mode) {
  case 0: {
    dspVoice[v].adsr.mode = ADSR_MODE_LINEAR;
    dspVoice[v].adsr.data.linear.aTime = adsr->data.linear.atime;
    dspVoice[v].adsr.data.linear.dTime = adsr->data.linear.dtime;
    if ((sl = adsr->data.linear.slevel << 3) > 0x7fff) {
      sl = 0x7fff;
    }

    dspVoice[v].adsr.data.linear.sLevel = sl;
    dspVoice[v].adsr.data.linear.rTime = adsr->data.linear.rtime;
    break;
  }
  case 1:
  case 2:
    dspVoice[v].adsr.mode = ADSR_MODE_DLS;
    dspVoice[v].adsr.data.dls.aMode = 0;
    if (mode == 1) {
      dspVoice[v].adsr.data.dls.aTime = adsrConvertTimeCents(adsr->data.dls.atime) & 0xFFFF;
      dspVoice[v].adsr.data.dls.dTime = adsrConvertTimeCents(adsr->data.dls.dtime) & 0xFFFF;

      sl = adsr->data.dls.slevel >> 2;
      if (sl > 0x3ff) {
        sl = 0x3ff;
      }

      dspVoice[v].adsr.data.dls.sLevel = 193 - dspScale2IndexTab[sl];
    } else {
      dspVoice[v].adsr.data.dls.aTime = adsr->data.dls.atime & 0xFFFF;
      dspVoice[v].adsr.data.dls.dTime = adsr->data.dls.dtime & 0xFFFF;
      dspVoice[v].adsr.data.dls.sLevel = adsr->data.dls.slevel;
    }

    dspVoice[v].adsr.data.dls.rTime = adsr->data.dls.rtime;
  }

  dspVoice[v].changed[0] |= 0x10;
}

// Virtual samples, first in 1.5 Patch 3; they need the per-transfer ARAM callbacks (note 52)
#if MUSY_VERSION >= MUSY_VERSION_CHECK(1, 5, 3)
void hwSetVirtualSampleLoopBuffer(u32 voice, void *addr, u32 len) {
  dspVoice[voice].vSampleInfo.loopBufferAddr = addr;
  dspVoice[voice].vSampleInfo.loopBufferLength = len;
}

bool hwGetVirtualSampleState(u32 voice) { return dspVoice[voice].vSampleInfo.inLoopBuffer; }

u8 hwGetSampleType(u32 voice) { return dspVoice[voice].smp_info.compType; }

u16 hwGetSampleID(u32 voice) { return dspVoice[voice].smp_id; }
#endif

#if MUSY_VERSION >= MUSY_VERSION_CHECK(2, 0, 2)
void *hwGetSampleExtraData(u32 voice) { return dspVoice[voice].smp_info.extraData; }
#endif

void hwSetStreamLoopPS(u32 voice, u8 ps) { dspVoice[voice].streamLoopPS = ps; }

void hwStart(u32 v, u8 studio) {
  dspVoice[v].singleOffset = salTimeOffset;
  salActivateVoice(&dspVoice[v], studio);
}

void hwKeyOff(u32 v) { dspVoice[v].changed[salTimeOffset] |= 0x40; }

void hwSetPitch(u32 v, u16 speed) {
  DSPvoice *dsp_vptr = &dspVoice[v];

  if (speed >= 0x4000) {
    speed = 0x3fff;
  }

  if (dsp_vptr->lastUpdate.pitch != 0xff &&
      speed * 16 == dsp_vptr->pitch[dsp_vptr->lastUpdate.pitch]) {
    return;
  }

  dsp_vptr->pitch[salTimeOffset] = speed * 16;
  dsp_vptr->changed[salTimeOffset] |= 8;
  dsp_vptr->lastUpdate.pitch = salTimeOffset;
}

void hwSetSRCType(u32 v, u8 salSRCType) {
  static u16 dspSRCType[3] = {SAL_SRC_POLYPHASE, SAL_SRC_LINEAR, SAL_SRC_NONE};
  struct DSPvoice *dsp_vptr = &dspVoice[v];
#if MUSY_TARGET == MUSY_TARGET_PC_DSP
  if (salSRCType >= 3) {
    return;
  }
#endif
  dsp_vptr->srcTypeSelect = dspSRCType[salSRCType];
  dsp_vptr->changed[0] |= 0x100;
}

void hwSetPolyPhaseFilter(u32 v, u8 salCoefSel) {
  static u16 dspCoefSel[3] = {0, 1, 2};
  DSPvoice *dsp_vptr = &dspVoice[v];
#if MUSY_TARGET == MUSY_TARGET_PC_DSP || MUSY_VERSION >= MUSY_VERSION_CHECK(2, 0, 4)
  dsp_vptr->srcCoefSelect = dspCoefSel[1];
#else
  dsp_vptr->srcCoefSelect = dspCoefSel[salCoefSel];
#endif
  dsp_vptr->changed[0] |= 0x80;
}

#if MUSY_VERSION >= MUSY_VERSION_CHECK(2, 0, 1)
#if MUSY_VERSION >= MUSY_VERSION_CHECK(2, 0, 4)
void hwLowPassFrqToCoef(u32 index, u32 frq, u16 *_a0, u16 *_b1) {
#else
void hwLowPassFrqToCoef(u32 frq, u16 *_a0, u16 *_b1) {
#endif

  float c;  // f30
  float b1; // f31

#if MUSY_TARGET == MUSY_TARGET_PC
  c = 2.0f - sndCos(((float)(2 * M_PI) * frq) / synthInfo.mixFrq);
#elif MUSY_TARGET == MUSY_TARGET_PC_DSP
  c = 2.0f - sndCos(frq * (float)(2 * M_PI / 32000.0));
#else
  c = 2.0f - sndCos(((float)(2 * M_PI) * frq) / 32000.0f);
#endif
  b1 = c > 1.0f ? (sndSqrt((c * c) - 1.0f) - c) : -1.0f;
  b1 = CLAMP(b1, -1.0f, 1.0f);
  *_a0 = 32768.0f * (1.0f + b1);
  *_b1 = 32768.0f * -b1;
}

void hwSetFilter(u32 v, u8 mode, u16 coefA, u16 coefB) {
  struct DSPvoice *dsp_vptr = &dspVoice[v]; // r31
  if (dsp_vptr->filter.on == 0) {
    if (mode == 1) {
      dsp_vptr->filter.on = 1;
      dsp_vptr->filter.coefA = coefA;
      dsp_vptr->filter.coefB = coefB;
      dsp_vptr->changed[0] |= 0xC00;
    }
  } else {
    if (mode == 1) {
      dsp_vptr->filter.coefA = coefA;
      dsp_vptr->filter.coefB = coefB;
      dsp_vptr->changed[0] |= 0x800;
      return;
    }
    dsp_vptr->filter.on = 0;
    dsp_vptr->changed[0] |= 0x400;
  }
}
#endif

static void SetupITD(DSPvoice *dsp_vptr, u8 pan) {
  dsp_vptr->itdShiftL = ((u16 *)itdOffTab)[pan];
#if MUSY_VERSION >= MUSY_VERSION_CHECK(2, 0, 4)
  dsp_vptr->itdShiftR = 32 - dsp_vptr->itdShiftL;
#else
  dsp_vptr->itdShiftR = 32 - itdOffTab[pan];
#endif
  dsp_vptr->changed[0] |= 0x200;
}

void hwSetITDMode(u32 v, u8 mode) {
  if (!mode) {
    dspVoice[v].flags |= 0x80000000;
    dspVoice[v].itdShiftL = 16;
    dspVoice[v].itdShiftR = 16;
    return;
  }
  dspVoice[v].flags &= ~0x80000000;
}

#define hwGetITDMode(dsp_vptr) (dsp_vptr->flags & 0x80000000)

void hwSetVolume(u32 v, u8 table, float vol, u32 pan, u32 span, float auxa, float auxb) {
  SAL_VOLINFO vi;                    // r1+0x24
  u16 il;                            // r30
  u16 ir;                            // r29
  u16 is;                            // r28
  DSPvoice *dsp_vptr = &dspVoice[v]; // r31
#if MUSY_TARGET == MUSY_TARGET_PC_DSP
  // An LFO can make the volume negative, the library then reads in front of the volume table
  vol = vol < 0.f ? 0.f : vol;
  auxa = auxa < 0.f ? 0.f : auxa;
  auxb = auxb < 0.f ? 0.f : auxb;
#endif
  if (vol >= 1.f) {
    vol = 1.f;
  }

  if (auxa >= 1.f) {
    auxa = 1.f;
  }

  if (auxb >= 1.f) {
    auxb = 1.f;
  }

  salCalcVolume(table, &vi, vol, pan, span, auxa, auxb, hwGetITDMode(dsp_vptr) != 0,
                dspStudio[dsp_vptr->studio].type == SND_STUDIO_TYPE_DPL2);
#if MUSY_TARGET == MUSY_TARGET_PC
  dsp_vptr->pan = pan;
  dsp_vptr->span = span;
  dsp_vptr->volRear[0] = 32767.f * vi.volRearL;
  dsp_vptr->volRear[1] = 32767.f * vi.volRearR;
#endif

  il = 32767.f * vi.volL;
  ir = 32767.f * vi.volR;
  is = 32767.f * vi.volS;

  if (dsp_vptr->lastUpdate.vol == 0xff || dsp_vptr->volL != il || dsp_vptr->volR != ir ||
      dsp_vptr->volS != is) {
    dsp_vptr->volL = il;
    dsp_vptr->volR = ir;
    dsp_vptr->volS = is;
    dsp_vptr->changed[0] |= 1;
    dsp_vptr->lastUpdate.vol = 0;
  }

  il = 32767.f * vi.volAuxAL;
  ir = 32767.f * vi.volAuxAR;
  is = 32767.f * vi.volAuxAS;

  if (dsp_vptr->lastUpdate.volA == 0xff || dsp_vptr->volLa != il || dsp_vptr->volRa != ir ||
      dsp_vptr->volSa != is) {
    dsp_vptr->volLa = il;
    dsp_vptr->volRa = ir;
    dsp_vptr->volSa = is;
    dsp_vptr->changed[0] |= 2;
    dsp_vptr->lastUpdate.volA = 0;
  }

  il = 32767.f * vi.volAuxBL;
  ir = 32767.f * vi.volAuxBR;
  is = 32767.f * vi.volAuxBS;

  if (dsp_vptr->lastUpdate.volB == 0xff || dsp_vptr->volLb != il || dsp_vptr->volRb != ir ||
      dsp_vptr->volSb != is) {
    dsp_vptr->volLb = il;
    dsp_vptr->volRb = ir;
    dsp_vptr->volSb = is;
    dsp_vptr->changed[0] |= 4;
    dsp_vptr->lastUpdate.volB = 0;
  }

  if (hwGetITDMode(dsp_vptr)) {
    SetupITD(dsp_vptr, (pan >> 16));
  }
}

void hwOff(s32 vid) { salDeactivateVoice(&dspVoice[vid]); }

void hwSetAUXProcessingCallbacks(u8 studio, SND_AUX_CALLBACK auxA, void *userA,
                                 SND_AUX_CALLBACK auxB, void *userB) {
  dspStudio[studio].auxAHandler = auxA;
  dspStudio[studio].auxAUser = userA;
  dspStudio[studio].auxBHandler = auxB;
  dspStudio[studio].auxBUser = userB;
}

void hwActivateStudio(u8 studio, bool isMaster, SND_STUDIO_TYPE type) {
  salActivateStudio(studio, isMaster, type);
}

void hwDeactivateStudio(u8 studio) { salDeactivateStudio(studio); }

void hwChangeStudioMix(u8 studio, u32 isMaster) { dspStudio[studio].isMaster = isMaster; }

bool hwIsStudioActive(u8 studio) { return dspStudio[studio].state == DSP_STUDIO_STATE_ACTIVE; }

bool hwAddInput(u8 studio, SND_STUDIO_INPUT *in_desc) {
  return salAddStudioInput(&dspStudio[studio], in_desc);
}

bool hwRemoveInput(u8 studio, SND_STUDIO_INPUT *in_desc) {
  return salRemoveStudioInput(&dspStudio[studio], in_desc);
}

void hwChangeStudio(u32 v, u8 studio) { salReconnectVoice(&dspVoice[v], studio); }

u32 hwGetPos(u32 v) {
#if MUSY_TARGET == MUSY_TARGET_PC
  return dspVoice[v].state == DSP_VOICE_STATE_PLAYING ? dspVoice[v].playInfo.posHi : 0;
#else
  unsigned long pos; // r31
  unsigned long off; // r30
  if (dspVoice[v].state != DSP_VOICE_STATE_PLAYING) {
    return 0;
  }

#if MUSY_TARGET == MUSY_TARGET_PC_DSP
  pos = 0;
#endif
  switch (dspVoice[v].smp_info.compType) {
  case SAMPLE_TYPE_ADPCM:
  case SAMPLE_TYPE_ADPCM_PLUS:
  case SAMPLE_TYPE_ADPCM_STREAM:
  case SAMPLE_TYPE_ADPCM_VIRTUAL:
    pos = ((dspVoice[v].currentAddr - DSP_SAMPLE_ADDR(dspVoice[v].smp_info.addr) * 2) / 16) *
          SND_STREAM_ADPCM_BLKSIZE;
    off = dspVoice[v].currentAddr & 0xf;
    if (off >= 2) {
      pos += off - 2;
    }
    break;
  case SAMPLE_TYPE_PCM8:
    pos = dspVoice[v].currentAddr - DSP_SAMPLE_ADDR(dspVoice[v].smp_info.addr);
    break;
  case SAMPLE_TYPE_PCM16:
#if MUSY_VERSION >= MUSY_VERSION_CHECK(2, 0, 2) && MUSY_TARGET != MUSY_TARGET_PC_DSP
  case SAMPLE_TYPE_PCM16_VIRTUAL:
#endif
    pos = dspVoice[v].currentAddr - (DSP_SAMPLE_ADDR(dspVoice[v].smp_info.addr) / 2);
    break;
#if MUSY_VERSION >= MUSY_VERSION_CHECK(2, 0, 4)
  default:
    pos = 0;
    break;
#endif
  }

  return pos;
#endif
}

// 1.5 Patch 3 (note 52): transfers report completion through a per-transfer callback
#if MUSY_VERSION >= MUSY_VERSION_CHECK(2, 0, 4)
void hwFlushStream(void *base, u32 offset, u32 bytes, u8 hwStreamHandle, void (*callback)(size_t),
                   MUSY_HOST_USER user, u32 voice) {
#elif MUSY_VERSION >= MUSY_VERSION_CHECK(1, 5, 3)
void hwFlushStream(void *base, u32 offset, u32 bytes, u8 hwStreamHandle, void (*callback)(size_t),
                   MUSY_HOST_USER user) {
#else
void hwFlushStream(void *base, u32 offset, u32 bytes, u8 hwStreamHandle) {
#endif
  size_t aram; // r28
  size_t mram; // r29
  size_t len;
#if MUSY_TARGET == MUSY_TARGET_PC || MUSY_VERSION < MUSY_VERSION_CHECK(2, 0, 4)
  aram = aramGetStreamBufferAddress(hwStreamHandle, &len);
#endif
#if MUSY_TARGET != MUSY_TARGET_DOLPHIN
  if (!aram || offset > len || bytes > len - offset || (!base && bytes))
    return;
#if MUSY_VERSION >= MUSY_VERSION_CHECK(1, 5, 3)
  aramUploadData((u8 *)base + offset, aram + offset, bytes, 1, callback, user);
#else
  aramUploadData((u8*)base + offset, aram + offset, bytes, 1, NULL, 0);
#endif
#else
  bytes += (offset & 31);
  offset &= ~31;
  bytes = (bytes + 31) & ~31;
  mram = (u32)base + offset;
#if MUSY_TARGET == MUSY_TARGET_DOLPHIN
  DCStoreRange((void *)mram, bytes);
#endif
  // TODO: Platform specific audio memory handling
#if MUSY_VERSION >= MUSY_VERSION_CHECK(2, 0, 4)
  // The Wii build streams from main memory: only the cache needs to be written back.
#elif MUSY_VERSION >= MUSY_VERSION_CHECK(1, 5, 3)
  aramUploadData((void *)mram, aram + offset, bytes, 1, callback, user);
#else
  aramUploadData((void *)mram, aram + offset, bytes, 1);
#endif
#endif
}

void hwPrepareStreamBuffer() {}
u8 hwInitStream(u32 len) {
  // TODO: Platform specific audio memory handling
#if MUSY_TARGET == MUSY_TARGET_DOLPHIN && MUSY_VERSION >= MUSY_VERSION_CHECK(2, 0, 4)
  return 0;
#else
  return aramAllocateStreamBuffer(len);
#endif
}

void hwExitStream(u8 id) {
  // TODO: Platform specific audio memory handling
#if MUSY_TARGET == MUSY_TARGET_PC || MUSY_VERSION < MUSY_VERSION_CHECK(2, 0, 4)
  aramFreeStreamBuffer(id);
#endif
}

void *hwGetStreamPlayBuffer(u8 hwStreamHandle) {
  // TODO: Platform specific audio memory handling
  return (void *)aramGetStreamBufferAddress(hwStreamHandle, NULL);
}

#if MUSY_VERSION >= MUSY_VERSION_CHECK(2, 0, 2)
u32 hwGetStreamARAMAddr(u8 hwStreamHandle) {
  size_t len; // r1+0xC
  return aramGetStreamBufferAddress(hwStreamHandle, &len);
}
#endif

void *hwTransAddr(void *samples) { return samples; }

u32 hwFrq2Pitch(u32 frq) { return (frq * 4096.f) / synthInfo.mixFrq; }

void hwInitSampleMem(u32 baseAddr, u32 length) {
#line 940
  // clang-format off
  MUSY_ASSERT(baseAddr==0x00000000);
  // clang-format on
  // TODO: Platform specific audio memory handling
  aramInit(length);
}

void hwExitSampleMem() { aramExit(); }

static u32 convert_length(u32 len, u8 type) {
  switch (type) {
  case SAMPLE_TYPE_ADPCM:
  case SAMPLE_TYPE_ADPCM_PLUS:
  case SAMPLE_TYPE_ADPCM_STREAM:
  case SAMPLE_TYPE_ADPCM_VIRTUAL:
    len = (((u32)((len + 13) / SND_STREAM_ADPCM_BLKSIZE))) * SND_STREAM_ADPCM_BLKBYTES;
    break;
#if MUSY_VERSION >= MUSY_VERSION_CHECK(2, 0, 2)
  case SAMPLE_TYPE_PCM16_VIRTUAL:
#endif
  case SAMPLE_TYPE_PCM16:
    len *= 2;
    break;
  }
  return len;
}

// TODO: Platform specific audio memory handling
void hwSaveSample(void *header, void *data
#if MUSY_VERSION >= MUSY_VERSION_CHECK(2, 0, 1)
                  ,
                  ARAMInfo *aramInfo
#endif
) {
#if MUSY_TARGET == MUSY_TARGET_PC || MUSY_VERSION < MUSY_VERSION_CHECK(2, 0, 4)
#if MUSY_TARGET == MUSY_TARGET_DOLPHIN
  u32 len = ((u32 *)*((u32 *)header))[1] & 0xFFFFFF;
  u8 type = ((u32 *)*((u32 *)header))[1] >> 0x18;
#if MUSY_VERSION >= MUSY_VERSION_CHECK(2, 0, 0)
  (void)data; // 2.x debug register allocation (data before type)
#endif
  len = convert_length(len, type);
  *((u32 *)data) = (u32)aramStoreData((void *)*((u32 *)data), len
#if MUSY_VERSION >= MUSY_VERSION_CHECK(2, 0, 1)
                                      ,
                                      aramInfo
#endif
  );
#elif MUSY_TARGET == MUSY_TARGET_PC_DSP
  // All samples are PCM16 in the byte order of the PC, whatever their type says
  u32 len = (*(SAMPLE_HEADER **)header)->length & 0xFFFFFF;
  *(void **)data = aramStoreData(*(void **)data, len * 2, aramInfo);
#else
  const SAMPLE_HEADER *info = *(const SAMPLE_HEADER **)header;
  u8 type = info->length >> 24;
  u32 bytes = convert_length(info->length & 0xffffff, type);
  void *copy = aramStoreData(*(void **)data, bytes
#if MUSY_VERSION >= MUSY_VERSION_CHECK(2, 0, 1)
                                      ,
                                      NULL
#endif
  );
  if (copy && salPCIsPCM16(type)) {
    /* GC static PCM16 is BE on disk; stream PCM16 remains native order. */
    u8 *source = copy;
    for (u32 i = 0; i < bytes; i += 2) {
      s16 value = (s16)((u16)source[i] << 8 | source[i + 1]);
      memcpy(source + i, &value, sizeof(value));
    }
  }
  *(void **)data = copy;
#endif
#endif
}

// TODO: Platform specific audio memory handling
#if MUSY_VERSION >= MUSY_VERSION_CHECK(2, 0, 2)
u32 hwGetAvailableSampleMemory(ARAMInfo *ai) { return aramGetAvailableBytes(ai); }
#endif

// TODO: Platform specific audio memory handling
#if MUSY_VERSION >= MUSY_VERSION_CHECK(1, 5, 2)
void hwSetSaveSampleCallback(ARAMUploadCallback callback, unsigned long chunckSize) {
  aramSetUploadCallback(callback, chunckSize);
}
#endif

// TODO: Platform specific audio memory handling
void hwRemoveSample(void *header, void *data
#if MUSY_VERSION >= MUSY_VERSION_CHECK(2, 0, 1)
                    ,
                    ARAMInfo *aramInfo
#endif
) {
#if MUSY_TARGET == MUSY_TARGET_PC || MUSY_VERSION < MUSY_VERSION_CHECK(2, 0, 4)
  u32 len = (((u32 *)header))[1] & 0xFFFFFF;
  u8 type = (((u32 *)header))[1] >> 0x18;
#if MUSY_TARGET == MUSY_TARGET_PC_DSP
  len *= 2;
#else
  len = convert_length(len, type);
#endif
#if MUSY_VERSION <= MUSY_VERSION_CHECK(2, 0, 0)
  aramRemoveData(data, len);
#else
  aramRemoveData(data, len, aramInfo);
#endif
#endif
}

// TODO: Platform specific audio memory handling
void hwSyncSampleMem() {
#if MUSY_TARGET == MUSY_TARGET_PC || MUSY_VERSION < MUSY_VERSION_CHECK(2, 0, 4)
  aramSyncTransferQueue();
#endif
}

void hwFrameDone() {}

void sndSetHooks(SND_HOOKS *hooks) {
#if MUSY_VERSION <= MUSY_VERSION_CHECK(2, 0, 1)
  salHooks = *hooks;
#else
  salHooks.malloc = hooks->malloc;
  salHooks.mallocPhysical = hooks->malloc;
  salHooks.free = hooks->free;
#endif
}

#if MUSY_VERSION >= MUSY_VERSION_CHECK(2, 0, 2)
void sndSetHooksEx(SND_HOOKS_EX *hooks) {
  salHooks.malloc = hooks->malloc;
  salHooks.mallocPhysical = hooks->mallocPhysical;
  salHooks.free = hooks->free;
}
#endif
void hwEnableHRTF() {
  if (dspHRTFOn != FALSE) {
    return;
  }
  dspHRTFOn = TRUE;
  salInitHRTFBuffer();
}
void hwDisableHRTF() { dspHRTFOn = FALSE; }

// 2.0 Patch 2: DSP compressor (sndCompressorEnable/sndCompressorDisable)
#if MUSY_VERSION >= MUSY_VERSION_CHECK(2, 0, 2)
void hwEnableCompressor() { dspCompressorOn = TRUE; }

void hwDisableCompressor() { dspCompressorOn = FALSE; }
#endif

#if MUSY_VERSION >= MUSY_VERSION_CHECK(1, 5, 3)
u32 hwGetVirtualSampleID(u32 v) {
#if MUSY_TARGET != MUSY_TARGET_PC
  if (dspVoice[v].state == DSP_VOICE_STATE_INACTIVE) {
    return 0xFFFFFFFF;
  }
#endif
  return dspVoice[v].virtualSampleID;
}

bool hwVoiceInStartup(u32 v) { return dspVoice[v].state == DSP_VOICE_STATE_STARTING; }
#endif
