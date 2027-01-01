// The DSP program in C: executes the command lists that salBuildCommandList creates for the real
// DSP of the GameCube. This is a decompilation of the one in Factor 5's sound slave of 2004, the PC
// program that plays the sounds of SoundTool 2. Its samples are always PCM16.

#include <assert.h>
#include <math.h>
#include <string.h>

#include "musyx/aramdma.h"
#include "musyx/assert.h"
#include "musyx/dspvoice.h"
#include "musyx/hardware.h"
#include "musyx/sal.h"

#include "hw_pcdsp_internal.h"
#include "hw_pcdsp_tables.inc"

// Resampling filters with four taps in 1.15 format. The first three have 128 phases.
#define NUM_FILTERS 3
#define FILTER_TAPS 4
#define FILTER_PHASES 128
#define FILTER_LENGTH (FILTER_TAPS * FILTER_PHASES)
#define LINEAR_PHASES 0x10000
#define COEF_ONE 32768

static s16 srcCoef[NUM_FILTERS][FILTER_PHASES][FILTER_TAPS];
static s16 srcCoefLinear[LINEAR_PHASES][FILTER_TAPS];

// The DSP has these filters in its coefficient ROM: a sinc function with a window. The first has
// half of the bandwidth and the last has all of it, both with a Hamming window. The one between
// them is the table of the chorus.
static void CalculateFilter(u32 filter) {
  const double pi = 3.14159265358979323846;
  const double center = (FILTER_LENGTH - 1) / 2.0;
  double h[FILTER_LENGTH];
  double sum = 0.0;
  double gain;
  u32 i;

  for (i = 0; i < FILTER_LENGTH; ++i) {
    const double x = i - center; // never 0
    const double angle = pi * x / (filter == 0 ? 2 * FILTER_PHASES : FILTER_PHASES);
    const double window = 0.54 + 0.46 * cos(2 * pi * x / (FILTER_LENGTH - 1));

    h[i] = sin(angle) / angle * window;
    sum += h[i];
  }

  gain = (double)COEF_ONE * FILTER_PHASES / sum;
  for (i = 0; i < FILTER_LENGTH; ++i) {
    srcCoef[filter][FILTER_PHASES - 1 - i % FILTER_PHASES][i / FILTER_PHASES] =
        (s16)floor(h[i] * gain + 0.5);
  }
}

void dspEmuInit(void) {
  u32 i;

  CalculateFilter(0);
  for (i = 0; i < FILTER_LENGTH; ++i) {
    srcCoef[1][i / FILTER_TAPS][i % FILTER_TAPS] = rsmpTab12khz[i / FILTER_TAPS][i % FILTER_TAPS];
  }
  CalculateFilter(2);
  for (i = 0; i < LINEAR_PHASES; ++i) {
    srcCoefLinear[i][0] = i == 0 ? COEF_ONE - 1 : (LINEAR_PHASES - i) >> 1;
    srcCoefLinear[i][1] = i >> 1;
  }
}

#define SAMPLE_ADDR(hi, lo) (((u32)(hi) << 16) | (u32)(lo))

#define SUBFRAME_SAMPLES 32
#define FRAME_SAMPLES 160
#define SUBFRAME_GROUPS 8 // groups of four samples
#define FRAME_GROUPS 40
#define POLYPHASE_SHIFT 25 // 128 phases
#define LINEAR_SHIFT 16
#define OUTPUT_SAMPLES 240
#define MIX_CHANNELS 3 // left, right, surround: interleaved in groups of four samples

// Commands of the DSP program. The slave ignores all others.
enum {
  DSP_CMD_SETUP = 0,
  DSP_CMD_DL_AND_VOL_MIX = 1,
  DSP_CMD_PB_ADDR = 2,
  DSP_CMD_PROCESS = 3,
  DSP_CMD_MIX_AUXA = 4,
  DSP_CMD_MIX_AUXB = 5,
  DSP_CMD_UPLOAD_LRS = 6,
  DSP_CMD_MIX_AUXB_NOWRITE = 9,
  DSP_CMD_MORE = 13,
  DSP_CMD_OUTPUT = 14,
  DSP_CMD_END = 15,
  DSP_CMD_MIX_AUXB_LR = 16,
  DSP_CMD_SET_OPPOSITE_LR = 17,
  DSP_CMD_COMPRESSOR = 18,
};

typedef struct SRC_INFO {
  s32 *dest;     // offset 0x0
  s16 *smpBase;  // offset 0x4
  u16 *last;     // offset 0x8: last three samples of the previous call
  u32 frac;      // offset 0xC
  u32 pos;       // offset 0x10
  u32 ratioFrac; // offset 0x14
  u32 ratioInt;  // offset 0x18
  s32 end;       // offset 0x1C
  s32 loop;      // offset 0x20: negative without a loop
} SRC_INFO;

typedef struct MIXER {
  u8 type;       // offset 0x0: one of MIX_*
  s16 volL[4];   // offset 0x2
  s16 volR[4];   // offset 0xA
  s16 volS[4];   // offset 0x12
  s16 deltaL[4]; // offset 0x1A
  s16 deltaR[4]; // offset 0x22
  s16 deltaS[4]; // offset 0x2A
  s32 *dest;     // offset 0x34
  s32 lastL[2];  // offset 0x38
  s32 lastR[2];  // offset 0x40
  s32 lastS[2];  // offset 0x48
} MIXER;

#define DSP_FORMAT_ADPCM 0
#define DSP_FORMAT_PCM16 10
#define DSP_FORMAT_PCM8 25

#define MIX_MAIN 0
#define MIX_AUXA 1
#define MIX_AUXB 2

// Limits a value to 16 bits
static s32 Saturate(s32 value) { return value > 32767 ? 32767 : (value < -32768 ? -32768 : value); }

// Resamples one millisecond with a filter of four taps. The assembly has a version for each
// kind of ratio (below 1, below 2, 2 and more), they only differ in the number of steps.
// Returns TRUE at the end of a sample without a loop.
static u8 Resample(SRC_INFO *info, s16 (*coefs)[4], u32 shift) {
  s16 hist[4];
  s16 *coef;
  s32 *dest = info->dest;
  u32 frac = info->frac;
  u32 pos = info->pos;
  u32 steps;
  u32 i;

  hist[0] = info->last[0];
  hist[1] = info->last[1];
  hist[2] = info->last[2];
  hist[3] = info->smpBase[pos];
  for (i = 0; i < SUBFRAME_SAMPLES; ++i) {
    coef = coefs[frac >> shift];
    dest[i] = Saturate((hist[0] * coef[0] + hist[1] * coef[1]) >> 15) +
              Saturate((hist[2] * coef[2] + hist[3] * coef[3]) >> 15);
    frac += info->ratioFrac;
    steps = info->ratioInt;
    if (frac < info->ratioFrac) {
      ++steps;
    }
    for (; steps != 0; --steps) {
      ++pos;
      if (pos == (u32)info->end) {
        if (info->loop < 0) {
          for (++i; i < SUBFRAME_SAMPLES; ++i) {
            dest[i] = 0;
          }
          memcpy(info->last, hist, sizeof(hist));
          info->frac = 0;
          info->pos = info->end;
          return TRUE;
        }
        pos = info->loop;
      }
      hist[0] = hist[1];
      hist[1] = hist[2];
      hist[2] = hist[3];
      hist[3] = info->smpBase[pos];
    }
  }
  memcpy(info->last, hist, sizeof(hist));
  info->frac = frac;
  info->pos = pos;
  return FALSE;
}

#define ResampleSrc0Below1(info) Resample(info, srcCoef[0], POLYPHASE_SHIFT)
#define ResampleSrc0Below2(info) Resample(info, srcCoef[0], POLYPHASE_SHIFT)
#define ResampleSrc0Above2(info) Resample(info, srcCoef[0], POLYPHASE_SHIFT)
#define ResampleSrc1Below1(info) Resample(info, srcCoef[1], POLYPHASE_SHIFT)
#define ResampleSrc1Below2(info) Resample(info, srcCoef[1], POLYPHASE_SHIFT)
#define ResampleSrc1Above2(info) Resample(info, srcCoef[1], POLYPHASE_SHIFT)
#define ResampleSrc2Below1(info) Resample(info, srcCoef[2], POLYPHASE_SHIFT)
#define ResampleSrc2Below2(info) Resample(info, srcCoef[2], POLYPHASE_SHIFT)
#define ResampleSrc2Above2(info) Resample(info, srcCoef[2], POLYPHASE_SHIFT)
#define ResampleLinearBelow1(info) Resample(info, srcCoefLinear, LINEAR_SHIFT)
#define ResampleLinearBelow2(info) Resample(info, srcCoefLinear, LINEAR_SHIFT)
#define ResampleLinearAbove2(info) Resample(info, srcCoefLinear, LINEAR_SHIFT)

// Copies samples without a change of the pitch.
// The assembly clears one sample too many after the end of a sample, this version doesn't.
static u8 ResampleNone(SRC_INFO *info) {
  s32 last[4] = {0, 0, 0, 0};
  u32 pos = info->pos;
  u8 ended = FALSE;
  u32 i;

  for (i = 0; i < SUBFRAME_SAMPLES; ++i) {
    info->dest[i] = last[i & 3] = info->smpBase[pos++];
    if (pos == (u32)info->end) {
      pos = info->loop;
      if (info->loop < 0) {
        ended = TRUE;
        for (++i; i < SUBFRAME_SAMPLES; ++i) {
          info->dest[i] = 0;
        }
      }
    }
  }
  info->pos = pos;
  info->last[0] = last[1];
  info->last[1] = last[2];
  info->last[2] = last[3];
  return ended;
}

// Visual C++ keeps the sum of the output filter in a register of the FPU with 53 bits. Other
// compilers need a double for the same result.
typedef double OutputSum;

// Converts one channel of a frame from 32 kHz to 48 kHz
static void ConvertOutputRate(s16 *hist, s16 *src, s16 *dest) {
  static const u32 phases[3] = {0, 2, 1};
  u32 i;
  u32 j;
  u32 k;
  u32 index;
  s32 n;
  OutputSum sum;

  n = 0;
  for (i = 0; i < OUTPUT_SAMPLES / 3; ++i) {
    for (j = 0; j < 3; ++j) {
      sum = 0.0f;
      for (k = 0; k < 43; ++k) {
        index = phases[j] + k * 3;
        if (index < 128) {
          if (n - (s32)k >= 0) {
            sum += src[n - (s32)k] * (OutputSum)outputFilter[index];
          } else {
            sum += hist[43 + n - (s32)k] * (OutputSum)outputFilter[index];
          }
        }
      }
      sum = sum <= 32767.0f ? (sum >= -32768.0f ? sum : -32768.0f) : 32767.0f;
      *dest++ = (s16)sum;
      if (j != 0) {
        ++n;
      }
    }
  }
  memcpy(hist, src + FRAME_SAMPLES - 43, 43 * sizeof(s16));
}

// Applies the volume of the envelope, it changes after every sample
static void ApplyEnvelope(s32 *smp, s16 *volume, s16 delta) {
  s16 vol = *volume;
  u32 i;

  for (i = 0; i < SUBFRAME_SAMPLES; ++i) {
    smp[i] = (Saturate(smp[i]) * vol) >> 15;
    vol += delta;
  }
  *volume = vol;
}

void dspEmuLowPass(s32 *smp, s16 *yn1, u16 a0, u16 b0) {
  u32 i;
  s32 y = *yn1;
  s32 a = a0;
  s32 b = b0;

  for (i = 0; i < SUBFRAME_SAMPLES; ++i) {
    smp[i] = smp[i] * a + y * b;
    smp[i] >>= 15;
    y = smp[i];
  }
  *yn1 = y;
}

// Adds a voice to a mix buffer with ramping volumes
// Adds one channel of a voice. The volumes belong to the four samples of a group.
static void MixChannel(s32 *dest, s32 *smp, s16 *vol, s16 *delta, s32 *last) {
  s32 value;
  u32 i;
  u32 j;

  for (i = 0; i < SUBFRAME_SAMPLES / 4; ++i) {
    for (j = 0; j < 4; ++j) {
      value = (Saturate(smp[i * 4 + j]) * vol[j]) >> 15;
      dest[i * 4 * MIX_CHANNELS + j] += value;
      vol[j] += delta[j];
      if (j >= 2) {
        last[j - 2] = value;
      }
    }
  }
}

static void MixVoice(MIXER *mix, s32 *smpL, s32 *smpR, s32 *smpS) {
  MixChannel(mix->dest, smpL, mix->volL, mix->deltaL, mix->lastL);
  MixChannel(mix->dest + 4, smpR, mix->volR, mix->deltaR, mix->lastR);
  MixChannel(mix->dest + 8, smpS, mix->volS, mix->deltaS, mix->lastS);
}

static s32 mainBuffer[FRAME_SAMPLES * MIX_CHANNELS];
static s32 auxABuffer[FRAME_SAMPLES * MIX_CHANNELS];
static s32 auxBBuffer[FRAME_SAMPLES * MIX_CHANNELS];
static _PB pb;
static _SPB spb;

// Which channels a voice has, see the DSP program. The mixer mode was changed after 1.5.
#define SURROUND_MASK surroundMask
#define MIX_CTRL_SURROUND 4
#define MIX_CTRL_AUXA 0x30
#define MIX_CTRL_AUXA_SURROUND 0x4080
#define MIX_CTRL_AUXB 0x4600
#define MIX_CTRL_AUXB_DIRECT 0x4000 // without the delays of the two ears
#define MIX_CTRL_AUXB_SURROUND 0x1000

// The newer version steps the volumes in a variable, the older ones in the parameters
#define RAMP(parameter) vol

static void SetupMixer(MIXER *mix, s16 volL, s16 volR, s16 volS, s16 deltaL, s16 deltaR,
                       s16 deltaS) {
  u16 surroundMask;
  s16 vol;

  switch (mix->type) {
  case MIX_MAIN:
    if ((pb.mixerCtrl & 8) == 0) {
      deltaL = deltaR = deltaS = 0;
    }
    surroundMask = 4;
    break;
  case MIX_AUXA:
    if ((pb.mixerCtrl & 0x40) == 0) {
      deltaL = deltaR = 0;
    }
    if ((pb.mixerCtrl & 0x100) == 0) {
      deltaS = 0;
    }
    surroundMask = 0x80;
    break;
  case MIX_AUXB:
    if ((pb.mixerCtrl & 0x800) == 0) {
      deltaL = deltaR = 0;
    }
    if ((pb.mixerCtrl & 0x2000) == 0) {
      deltaS = 0;
    }
    surroundMask = 0x1000;
    break;
  }
  mix->volL[0] = RAMP(volL) = volL;
  mix->volL[1] = RAMP(volL) += deltaL;
  mix->volL[2] = RAMP(volL) += deltaL;
  mix->volL[3] = RAMP(volL) += deltaL;
  mix->deltaL[0] = mix->deltaL[1] = mix->deltaL[2] = mix->deltaL[3] = deltaL * 4;
  mix->volR[0] = RAMP(volR) = volR;
  mix->volR[1] = RAMP(volR) += deltaR;
  mix->volR[2] = RAMP(volR) += deltaR;
  mix->volR[3] = RAMP(volR) += deltaR;
  mix->deltaR[0] = mix->deltaR[1] = mix->deltaR[2] = mix->deltaR[3] = deltaR * 4;
  if ((pb.mixerCtrl & SURROUND_MASK) != 0) {
    mix->volS[0] = RAMP(volS) = volS;
    mix->volS[1] = RAMP(volS) += deltaS;
    mix->volS[2] = RAMP(volS) += deltaS;
    mix->volS[3] = RAMP(volS) += deltaS;
    mix->deltaS[0] = mix->deltaS[1] = mix->deltaS[2] = mix->deltaS[3] = deltaS * 4;
  } else {
    mix->volS[0] = mix->volS[1] = mix->volS[2] = mix->volS[3] = 0;
    mix->deltaS[0] = mix->deltaS[1] = mix->deltaS[2] = mix->deltaS[3] = 0;
  }
}

// Handles one millisecond of a voice
static void ProcessVoice(s32 *mainDest, s32 *auxADest, s32 *auxBDest, s32 *smp) {
  SRC_INFO info;
  MIXER mixMain;
  MIXER mixAuxA;
  MIXER mixAuxB;
  s32 *smpL;
  s32 *smpR;
  u8 ended;

  mixMain.dest = mainDest;
  mixAuxA.dest = auxADest;
  mixAuxB.dest = auxBDest;
  mixMain.type = MIX_MAIN;
  mixAuxA.type = MIX_AUXA;
  mixAuxB.type = MIX_AUXB;
  info.ratioInt = pb.src.ratioHi;
  info.ratioFrac = (u32)pb.src.ratioLo << 16;
  SetupMixer(&mixMain, pb.mix.vL, pb.mix.vR, pb.mix.vS, pb.mix.vDeltaL, pb.mix.vDeltaR,
             pb.mix.vDeltaS);
  if ((pb.mixerCtrl & MIX_CTRL_AUXA) != 0) {
    SetupMixer(&mixAuxA, pb.mix.vAuxAL, pb.mix.vAuxAR, pb.mix.vAuxAS, pb.mix.vDeltaAuxAL,
               pb.mix.vDeltaAuxAR, pb.mix.vDeltaAuxAS);
  }
  if ((pb.mixerCtrl & MIX_CTRL_AUXB) != 0) {
    SetupMixer(&mixAuxB, pb.mix.vAuxBL, pb.mix.vAuxBR, pb.mix.vAuxBS, pb.mix.vDeltaAuxBL,
               pb.mix.vDeltaAuxBR, pb.mix.vDeltaAuxBS);
  }
  info.last = pb.src.last_samples;
  info.dest = smp;
  switch (pb.addr.format) {
  case DSP_FORMAT_ADPCM:
    assert(0);
    return;
  case DSP_FORMAT_PCM16:
    break;
  case DSP_FORMAT_PCM8:
    assert(0);
    return;
  default:
    return;
  }
  info.smpBase = (s16 *)aramBase;
  info.pos = SAMPLE_ADDR(pb.addr.currentAddressHi, pb.addr.currentAddressLo);
  info.frac = (u32)pb.src.currentAddressFrac << 16;
  info.loop = SAMPLE_ADDR(pb.addr.loopAddressHi, pb.addr.loopAddressLo);
  info.end = SAMPLE_ADDR(pb.addr.endAddressHi, pb.addr.endAddressLo);
  if (pb.addr.loopFlag == 0) {
    info.loop = 0x80000000;
  } else {
    ++info.end;
  }
  ended = TRUE; // unknown filters stop the voice, the original doesn't set a value
  switch (pb.srcSelect) {
  case 0:
    switch (pb.coefSelect) {
    case 0:
      switch (info.ratioInt) {
      case 0:
        ended = ResampleSrc0Below1(&info);
        break;
      case 1:
        ended = ResampleSrc0Below2(&info);
        break;
      default:
        ended = ResampleSrc0Above2(&info);
        break;
      }
      break;
    case 1:
      switch (info.ratioInt) {
      case 0:
        ended = ResampleSrc1Below1(&info);
        break;
      case 1:
        ended = ResampleSrc1Below2(&info);
        break;
      default:
        ended = ResampleSrc1Above2(&info);
        break;
      }
      break;
    case 2:
      switch (info.ratioInt) {
      case 0:
        ended = ResampleSrc2Below1(&info);
        break;
      case 1:
        ended = ResampleSrc2Below2(&info);
        break;
      default:
        ended = ResampleSrc2Above2(&info);
        break;
      }
      break;
    }
    break;
  case 1:
    switch (info.ratioInt) {
    case 0:
      ended = ResampleLinearBelow1(&info);
      break;
    case 1:
      ended = ResampleLinearBelow2(&info);
      break;
    default:
      ended = ResampleLinearAbove2(&info);
      break;
    }
    break;
  case 2:
    ended = ResampleNone(&info);
    break;
  }
  if (ended) {
    pb.state = DSP_PB_STATE_STOPPED;
  } else {
    pb.addr.currentAddressHi = info.pos >> 16;
    pb.addr.currentAddressLo = info.pos;
    pb.src.currentAddressFrac = info.frac >> 16;
  }
  ApplyEnvelope(smp, (s16 *)&pb.ve.currentVolume, pb.ve.currentDelta);
  if (pb.lpf.flag == 1) {
    dspEmuLowPass(smp, (s16 *)&pb.lpf.yn1, pb.lpf.a0, pb.lpf.b0);
  }
  if (pb.itd.flag == 1) {
    smpL = smp - pb.itd.shiftL;
    smpR = smp - pb.itd.shiftR;
    if (pb.itd.shiftL != pb.itd.targetShiftL) {
      if (pb.itd.shiftL < pb.itd.targetShiftL) {
        ++pb.itd.shiftL;
      } else {
        --pb.itd.shiftL;
      }
    }
    if (pb.itd.shiftR != pb.itd.targetShiftR) {
      if (pb.itd.shiftR < pb.itd.targetShiftR) {
        ++pb.itd.shiftR;
      } else {
        --pb.itd.shiftR;
      }
    }
  } else {
    smpL = smpR = smp;
  }
  MixVoice(&mixMain, smpL, smpR, smp);
  pb.dpop.aL = mixMain.lastL[1];
  pb.dpop.aR = mixMain.lastR[1];
  pb.mix.vL = mixMain.volL[0];
  pb.mix.vR = mixMain.volR[0];
  if ((pb.mixerCtrl & MIX_CTRL_SURROUND) != 0) {
    pb.dpop.aS = mixMain.lastS[1];
    pb.mix.vS = mixMain.volS[0];
  }
  if ((pb.mixerCtrl & MIX_CTRL_AUXA) != 0) {
    MixVoice(&mixAuxA, smpL, smpR, smp);
    pb.dpop.aAuxAL = mixAuxA.lastL[1];
    pb.dpop.aAuxAR = mixAuxA.lastR[1];
    pb.mix.vAuxAL = mixAuxA.volL[0];
    pb.mix.vAuxAR = mixAuxA.volR[0];
    if ((pb.mixerCtrl & MIX_CTRL_AUXA_SURROUND) != 0) {
      pb.dpop.aAuxAS = mixAuxA.lastS[1];
      pb.mix.vAuxAS = mixAuxA.volS[0];
    }
  }
  if ((pb.mixerCtrl & MIX_CTRL_AUXB) != 0) {
    if ((pb.mixerCtrl & MIX_CTRL_AUXB_DIRECT) != 0) {
      MixVoice(&mixAuxB, smp, smp, smp);
    } else {
      MixVoice(&mixAuxB, smpL, smpR, smp);
    }
    pb.dpop.aAuxBL = mixAuxB.lastL[1];
    pb.dpop.aAuxBR = mixAuxB.lastR[1];
    pb.mix.vAuxBL = mixAuxB.volL[0];
    pb.mix.vAuxBR = mixAuxB.volR[0];
    if ((pb.mixerCtrl & MIX_CTRL_AUXB_SURROUND) != 0) {
      pb.dpop.aAuxBS = mixAuxB.lastS[1];
      pb.mix.vAuxBS = mixAuxB.volS[0];
    }
  }
}

// Fills a mix buffer with ramps that hide the clicks of stopped voices
static void FillDepop(s32 *dest, s32 l, s32 r, s32 s, s32 deltaL, s32 deltaR, s32 deltaS) {
  u32 i;

  deltaL = (u32)deltaL << 2;
  deltaR = (u32)deltaR << 2;
  deltaS = (u32)deltaS << 2;
  for (i = 0; i < FRAME_SAMPLES / 4; ++i) {
    *dest++ = l;
    *dest++ = l;
    *dest++ = l;
    *dest++ = l;
    *dest++ = r;
    *dest++ = r;
    *dest++ = r;
    *dest++ = r;
    *dest++ = s;
    *dest++ = s;
    *dest++ = s;
    *dest++ = s;
    l += deltaL;
    r += deltaR;
    s += deltaS;
  }
}

// The 32-bit values of the studio blocks are aligned to 16 bits only
static s32 LoadS32(const u16 *ptr) {
  s32 value;

  memcpy(&value, ptr, sizeof(value));
  return value;
}

static void SetupStudio() {
  FillDepop(mainBuffer, LoadS32(&spb.dpopLHi), LoadS32(&spb.dpopRHi), LoadS32(&spb.dpopSHi),
            (s16)spb.dpopLDelta, (s16)spb.dpopRDelta, (s16)spb.dpopSDelta);
  FillDepop(auxABuffer, LoadS32(&spb.dpopALHi), LoadS32(&spb.dpopARHi), LoadS32(&spb.dpopASHi),
            (s16)spb.dpopALDelta, (s16)spb.dpopARDelta, (s16)spb.dpopASDelta);
  FillDepop(auxBBuffer, LoadS32(&spb.dpopBLHi), LoadS32(&spb.dpopBRHi), LoadS32(&spb.dpopBSHi),
            (s16)spb.dpopBLDelta, (s16)spb.dpopBRDelta, (s16)spb.dpopBSDelta);
}

static void UploadChannels(s32 *dest, s32 *src) {
  u32 ch;
  u32 i;

  for (ch = 0; ch < MIX_CHANNELS; ++ch) {
    for (i = 0; i < FRAME_SAMPLES / 4; ++i) {
      *dest++ = src[ch * 4 + i * 12];
      *dest++ = src[ch * 4 + i * 12 + 1];
      *dest++ = src[ch * 4 + i * 12 + 2];
      *dest++ = src[ch * 4 + i * 12 + 3];
    }
  }
}

static void DownloadChannels(s32 *dest, s32 *src) {
  u32 ch;
  u32 i;

  for (ch = 0; ch < MIX_CHANNELS; ++ch) {
    for (i = 0; i < FRAME_SAMPLES / 4; ++i) {
      dest[ch * 4 + i * 12] = *src++;
      dest[ch * 4 + i * 12 + 1] = *src++;
      dest[ch * 4 + i * 12 + 2] = *src++;
      dest[ch * 4 + i * 12 + 3] = *src++;
    }
  }
}

static void UploadSurround(s32 *dest, s32 *src) {
  s32 *surround = src + 8;
  u32 i;

  for (i = 0; i < FRAME_SAMPLES / 4; ++i) {
    *dest++ = surround[i * 12];
    *dest++ = surround[i * 12 + 1];
    *dest++ = surround[i * 12 + 2];
    *dest++ = surround[i * 12 + 3];
  }
}

// Starts a mix with a surround signal: left and right receive it with opposite signs
static void SetOppositeLR(s32 *dest, s32 *src) {
  s32 *d;
  u32 i;

  for (i = 0; i < FRAME_SAMPLES / 4; ++i) {
    d = &dest[i * 12];
    d[4] = -(d[0] = *src++);
    d[5] = -(d[1] = *src++);
    d[6] = -(d[2] = *src++);
    d[7] = -(d[3] = *src++);
    d[8] = d[9] = d[10] = d[11] = 0;
  }
}

static void AddBuffer(s32 *dest, s32 *src) {
  u32 i;

  for (i = 0; i < FRAME_SAMPLES * MIX_CHANNELS; ++i) {
    *dest++ += *src++;
  }
}

// Adds a stereo signal, the right channel is subtracted
static void AddBufferOpposite(s32 *dest, s32 *src) {
  s32 *d;
  s32 *s;
  u32 i;

  for (i = 0; i < FRAME_SAMPLES / 4; ++i) {
    d = &dest[i * 12];
    s = &src[i * 12];
    d[0] += s[0];
    d[1] += s[1];
    d[2] += s[2];
    d[3] += s[3];
    d[4] -= s[4];
    d[5] -= s[5];
    d[6] -= s[6];
    d[7] -= s[7];
  }
}

// Work memory: two channels of samples for the output, otherwise one with 32 bits
static union {
  s16 channels[2][FRAME_SAMPLES * 2];
  s32 mix[FRAME_SAMPLES * 2];
} tempBuffer;

// Output with 48 kHz, the original reuses the mix buffers
static s16 outputLeft[OUTPUT_SAMPLES];
static s16 outputRight[OUTPUT_SAMPLES];

// Writes one frame with 48 kHz
static void WriteOutput(s16 *dest, s32 *mix) {
  static s16 histL[43];
  static s16 histR[43];
  s16 *left;
  s16 *right;
  u32 i;

  left = tempBuffer.channels[0];
  right = tempBuffer.channels[1];
#define ASM_SPLIT
  for (i = 0; i < FRAME_SAMPLES; ++i) {
    left[i] = Saturate(mix[i / 4 * 12 + i % 4]);
    right[i] = Saturate(mix[i / 4 * 12 + i % 4 + 4]);
  }
#undef ASM_SPLIT
  ConvertOutputRate(histL, tempBuffer.channels[0], outputLeft);
  ConvertOutputRate(histR, tempBuffer.channels[1], outputRight);
  left = outputLeft;
  right = outputRight;
  for (i = 0; i < OUTPUT_SAMPLES; ++i) {
    *dest++ = *left++;
    *dest++ = *right++;
  }
}

// Copies one channel into a mix buffer, destOffset is in bytes
static void CopyWithVolume(s32 *dest, s32 *src, u16 vol, u32 destOffset) {
  double value;
  double rounded;
  u32 i;

  dest += destOffset / sizeof(s32);
  for (i = 0; i < FRAME_SAMPLES; ++i) {
    // The FPU rounds to the nearest integer, and to an even one in the middle
    value = (double)src[i] * vol / 32768.0;
    rounded = floor(value + 0.5);
    if (rounded - value == 0.5 && fmod(rounded, 2.0) != 0.0) {
      rounded -= 1.0;
    }
    dest[i / 4 * 12 + i % 4] = (s32)rounded;
  }
}

// Mixes the output of another studio.
// Bug: the signal replaces the content of the buffers and all three channels are not added.
static void MixStudioInput(s32 *src, u16 vol, u16 volA, u16 volB) {
  if (vol != 0) {
    memcpy(tempBuffer.mix, src, FRAME_SAMPLES * sizeof(s32));
    CopyWithVolume(mainBuffer, tempBuffer.mix, vol, 0);
  }
  src += FRAME_SAMPLES;
  if (volA != 0) {
    memcpy(tempBuffer.mix, src, FRAME_SAMPLES * sizeof(s32));
    CopyWithVolume(auxABuffer, tempBuffer.mix, volA, 16);
  }
  src += FRAME_SAMPLES;
  if (volB != 0) {
    memcpy(tempBuffer.mix, src, FRAME_SAMPLES * sizeof(s32));
    CopyWithVolume(auxBBuffer, tempBuffer.mix, volB, 32);
  }
}

// The first samples of a voice with ear delays are the last ones of the previous frame
static void LoadDelayLine(s32 *dest, s16 *src) {
  u32 i;

  for (i = 0; i < SUBFRAME_SAMPLES; ++i) {
    *dest++ = *src++;
  }
}

static void SaveDelayLine(s16 *dest, s32 *src) {
  u32 i;

  for (i = 0; i < SUBFRAME_SAMPLES; ++i) {
    *dest++ = *src++;
  }
}

void dspEmuExecute(u16 *list, u16 size) {
  static u16 commands[DSP_LIST_CHUNK / sizeof(u16)];
  static u16 patches[0x80 / sizeof(u16)];
  u16 *cmd;
  u16 *patch;
  s32 *smp;
  u32 i;
  u16 j;
  u16 *num;
  u16 op;
  u32 mixOffset;

  memcpy(commands, list, size);
  while (TRUE) {
    cmd = commands;
    while ((op = *cmd) != DSP_CMD_MORE) {
      switch (op) {
      case DSP_CMD_SETUP:
        spb = *(_SPB *)DSP_PTR(cmd[1], cmd[2]);
        cmd += 3;
        SetupStudio();
        break;
      case DSP_CMD_DL_AND_VOL_MIX:
        MixStudioInput((s32 *)DSP_PTR(cmd[1], cmd[2]), cmd[3], cmd[4], cmd[5]);
        cmd += 6;
        break;
      case DSP_CMD_PB_ADDR:
        pb = *(_PB *)DSP_PTR(cmd[1], cmd[2]);
        cmd += 3;
        break;
      case DSP_CMD_PROCESS:
        ++cmd;
        while (TRUE) {
          memcpy(patches, DSP_PTR(pb.update.dataHi, pb.update.dataLo), sizeof(patches));
          smp = tempBuffer.mix + SUBFRAME_SAMPLES;
          if (pb.itd.flag == 1) {
            LoadDelayLine(tempBuffer.mix, (s16 *)DSP_PTR(pb.itd.bufferHi, pb.itd.bufferLo));
          }
          patch = patches;
          num = pb.update.updNum;
          mixOffset = 0;
          for (i = 0; i < 5; ++i, ++num) {
            for (j = *num; j > 0; --j) {
              ((u16 *)&pb)[patch[0]] = patch[1];
              patch += 2;
            }
            if (pb.state == DSP_PB_STATE_PLAYING) {
              ProcessVoice(&mainBuffer[mixOffset], &auxABuffer[mixOffset], &auxBBuffer[mixOffset],
                           smp);
              smp += SUBFRAME_SAMPLES;
            }
            mixOffset += SUBFRAME_SAMPLES * MIX_CHANNELS;
          }
          if (pb.itd.flag == 1) {
            SaveDelayLine((s16 *)DSP_PTR(pb.itd.bufferHi, pb.itd.bufferLo), smp - SUBFRAME_SAMPLES);
          }
          *(_PB *)DSP_PTR(pb.currHi, pb.currLo) = pb;
          if (DSP_PTR(pb.nextHi, pb.nextLo) == NULL) {
            break;
          }
          pb = *(_PB *)DSP_PTR(pb.nextHi, pb.nextLo);
        }
        break;
      case DSP_CMD_MIX_AUXA:
        UploadChannels((s32 *)DSP_PTR(cmd[1], cmd[2]), auxABuffer);
        DownloadChannels(auxABuffer, (s32 *)DSP_PTR(cmd[3], cmd[4]));
        AddBuffer(mainBuffer, auxABuffer);
        cmd += 5;
        break;
      case DSP_CMD_MIX_AUXB:
        UploadChannels((s32 *)DSP_PTR(cmd[1], cmd[2]), auxBBuffer);
        DownloadChannels(auxBBuffer, (s32 *)DSP_PTR(cmd[3], cmd[4]));
        AddBuffer(mainBuffer, auxBBuffer);
        cmd += 5;
        break;
      case DSP_CMD_MIX_AUXB_LR:
        UploadChannels((s32 *)DSP_PTR(cmd[1], cmd[2]), auxBBuffer);
        DownloadChannels(auxBBuffer, (s32 *)DSP_PTR(cmd[3], cmd[4]));
        AddBufferOpposite(mainBuffer, auxBBuffer);
        cmd += 5;
        break;
      case DSP_CMD_UPLOAD_LRS:
        UploadChannels((s32 *)DSP_PTR(cmd[1], cmd[2]), mainBuffer);
        cmd += 3;
        break;
      case DSP_CMD_SET_OPPOSITE_LR:
        memcpy(tempBuffer.mix, DSP_PTR(cmd[1], cmd[2]), FRAME_SAMPLES * sizeof(s32));
        SetOppositeLR(mainBuffer, tempBuffer.mix);
        cmd += 3;
        break;
      case DSP_CMD_MIX_AUXB_NOWRITE:
        DownloadChannels(auxABuffer, (s32 *)DSP_PTR(cmd[1], cmd[2]));
        AddBuffer(mainBuffer, auxABuffer);
        cmd += 3;
        break;
      case DSP_CMD_OUTPUT:
        UploadSurround((s32 *)DSP_PTR(cmd[1], cmd[2]), mainBuffer);
        WriteOutput((s16 *)DSP_PTR(cmd[3], cmd[4]), mainBuffer);
        cmd += 5;
        break;
      case DSP_CMD_COMPRESSOR: // not emulated
        cmd += 5;
        break;
      case DSP_CMD_END:
        return;
      }
    }
    // The rest of the list
    memcpy(commands, DSP_PTR(cmd[1], cmd[2]), cmd[3]);
  }
}
