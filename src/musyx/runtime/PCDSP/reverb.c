// High quality reverb of the DSP backend, from the PC version of 2004

#include "musyx/musyx.h"

#include "musyx/sal.h"

#include <math.h>
#include <string.h>

// Samples have 24 bits, the reverb works on -1.0 to 1.0
#define FULL_SCALE 8388608.f

#define SAMPLES 160 // of a frame
#define SAMPLE_RATE 32000.f

static void DLsetdelay(_SND_REVHI_DELAYLINE *dl, f32 lag) {
  dl->outPoint = dl->inPoint - (s32)lag;
  while (dl->outPoint < 0) {
    dl->outPoint += dl->length;
  }
}

static void DLcreate(_SND_REVHI_DELAYLINE *dl, s32 len) {
  dl->length = len;
  dl->inputs = (f32 *)salMalloc(dl->length * sizeof(f32));
  memset(dl->inputs, 0, dl->length * sizeof(f32));
  dl->lastOutput = 0.f;
  DLsetdelay(dl, dl->length * 0.5f);
  dl->inPoint = 0;
  dl->outPoint = 0;
}

static void DLdelete(_SND_REVHI_DELAYLINE *dl) { salFree(dl->inputs); }

bool ReverbHICreate(_SND_REVHI_WORK *rv, f32 coloration, f32 time, f32 mix, f32 damping,
                    f32 preDelay, f32 crosstalk) {
  // Lengths of the comb and all-pass filters in samples
  static s32 lens[] = {1789, 1999, 2333, 433, 149, 47, 73, 67};
  u8 i;
  u8 k;

  if (coloration < 0.f || coloration > 1.f || time < 0.01f || time > 10.f || mix < 0.f ||
      mix > 1.f || crosstalk < 0.f || crosstalk > 1.f || damping < 0.f || damping > 1.f ||
      preDelay < 0.f || preDelay > 0.1f) {
    return FALSE;
  }

  memset(rv, 0, sizeof(_SND_REVHI_WORK));

  for (k = 0; k < 3; ++k) {
    for (i = 0; i < 3; ++i) {
      DLcreate(&rv->C[i + k * 3], lens[i] + 2);
      DLsetdelay(&rv->C[i + k * 3], (f32)lens[i]);
      rv->combCoef[i + k * 3] = (f32)pow(10., (lens[i] * -3) / ((double)SAMPLE_RATE * time));
    }

    for (i = 0; i < 2; ++i) {
      DLcreate(&rv->AP[i + k * 3], lens[i + 3] + 2);
      DLsetdelay(&rv->AP[i + k * 3], (f32)lens[i + 3]);
    }
    DLcreate(&rv->AP[k * 3 + 2], lens[k + 5] + 2);
    DLsetdelay(&rv->AP[k * 3 + 2], (f32)lens[k + 5]);
    rv->lpLastout[k] = 0.f;
  }

  rv->allPassCoeff = coloration;
  rv->level = mix;
  rv->crosstalk = crosstalk;
  rv->damping = damping;
  if (rv->damping < 0.05f) {
    rv->damping = 0.05f;
  }
  rv->damping = (f32)(1. - (rv->damping * (double)0.8f + (double)0.05f));

  if (preDelay != 0.f) {
    rv->preDelayTime = (s32)((double)preDelay * SAMPLE_RATE);
    for (i = 0; i < 3; ++i) {
      rv->preDelayLine[i] = (f32 *)salMalloc(rv->preDelayTime * sizeof(f32));
      memset(rv->preDelayLine[i], 0, rv->preDelayTime * sizeof(f32));
      rv->preDelayPtr[i] = rv->preDelayLine[i];
    }
  } else {
    rv->preDelayTime = 0;
    for (i = 0; i < 3; ++i) {
      rv->preDelayPtr[i] = NULL;
      rv->preDelayLine[i] = NULL;
    }
  }

  return TRUE;
}

bool ReverbHIModify(_SND_REVHI_WORK *rv, f32 coloration, f32 time, f32 mix, f32 damping,
                    f32 preDelay, f32 crosstalk) {
  u8 i;

  if (coloration < 0.f || coloration > 1.f || time < 0.01f || time > 10.f || mix < 0.f ||
      mix > 1.f || crosstalk < 0.f || crosstalk > 1.f || damping < 0.f || damping > 1.f ||
      preDelay < 0.f || preDelay > 100.f /* BUG: Create takes at most 0.1 */) {
    return FALSE;
  }

  rv->allPassCoeff = coloration;
  rv->level = mix;
  rv->crosstalk = crosstalk;
  rv->damping = damping;
  if (rv->damping < 0.05f) {
    rv->damping = 0.05f;
  }
  rv->damping = (f32)(1. - (rv->damping * (double)0.8f + (double)0.05f));

  for (i = 0; i < 9; ++i) {
    DLdelete(&rv->AP[i]);
  }
  for (i = 0; i < 9; ++i) {
    DLdelete(&rv->C[i]);
  }
  if (rv->preDelayTime != 0) {
    for (i = 0; i < 3; ++i) {
      salFree(rv->preDelayLine[i]);
    }
  }

  return ReverbHICreate(rv, coloration, time, mix, damping, preDelay, crosstalk);
}

// Moves both positions of a delay line to the next sample
#define DL_ADVANCE(dl)                                                                             \
  if (++(dl)->inPoint == (dl)->length) {                                                           \
    (dl)->inPoint = 0;                                                                             \
  }                                                                                                \
  if (++(dl)->outPoint == (dl)->length) {                                                          \
    (dl)->outPoint = 0;                                                                            \
  }

void ReverbHICallback(s32 *left, s32 *right, s32 *surround, SND_AUX_REVERBHI *rev) {
  _SND_REVHI_WORK *rv = &rev->rv;
  _SND_REVHI_DELAYLINE *dl;
  f32 *coef;
  f32 dry;
  f32 orig;
  f32 input;
  f32 sample;
  f32 sum;
  s32 *samples;
  s32 s;
  u8 j;
  u8 first; // delay line of the channel
  u8 k;
  f32 cross = rv->crosstalk * 0.5f;
  f32 invcross = 1.f - cross;
  dry = 1.f - rv->level;

  for (k = 0; k < 3; ++k) {
    switch (k) {
    case 0:
      if (cross != 0.f) {
        // Mix a part of each side into the other one
        for (s = 0; s < SAMPLES; ++s) {
          input = left[s] / FULL_SCALE;
          sample = right[s] / FULL_SCALE;
          sum = input * cross + sample * invcross;
          left[s] = (s32)((input * invcross + sample * cross) * FULL_SCALE);
          right[s] = (s32)(sum * FULL_SCALE);
        }
      }
      samples = left;
      break;
    case 1:
      samples = right;
      break;
    case 2:
      samples = surround;
      break;
    }

    first = k * 3;

    for (s = 0; s < SAMPLES; ++s) {
      orig = *samples / FULL_SCALE;

      if (rv->preDelayTime == 0) {
        sample = orig;
      } else {
        // BUG: the last sample of the line is never used, a line of one sample overruns
        sample = *rv->preDelayPtr[k];
        *rv->preDelayPtr[k] = orig;
        ++rv->preDelayPtr[k];
        if (rv->preDelayPtr[k] == rv->preDelayLine[k] + (rv->preDelayTime - 1)) {
          rv->preDelayPtr[k] = rv->preDelayLine[k];
        }
      }

      // Parallel comb filters
      sum = 0.f;
      dl = &rv->C[first];
      coef = &rv->combCoef[first];
      for (j = 0; j < 3; ++j, ++dl, ++coef) {
        dl->inputs[dl->inPoint] = *coef * dl->lastOutput + sample;
        dl->lastOutput = dl->inputs[dl->outPoint];
        sum += dl->lastOutput;
        DL_ADVANCE(dl);
      }

      // Two all-pass filters
      dl = &rv->AP[first];
      for (j = 0; j < 2; ++j, ++dl) {
        input = rv->allPassCoeff * dl->lastOutput + sum;
        dl->inputs[dl->inPoint] = input;
        input *= rv->allPassCoeff;
        sum = dl->lastOutput - input;
        dl->lastOutput = dl->inputs[dl->outPoint];
        DL_ADVANCE(dl);
      }

      // Low-pass filter
      rv->lpLastout[k] = rv->damping * rv->lpLastout[k] + sum * 0.3f;

      // Last all-pass filter
      dl = &rv->AP[first + 2];
      input = rv->allPassCoeff * dl->lastOutput + rv->lpLastout[k];
      dl->inputs[dl->inPoint] = input;
      input *= rv->allPassCoeff;
      sum = rv->level * (dl->lastOutput - input);
      dl->lastOutput = dl->inputs[dl->outPoint];
      DL_ADVANCE(dl);

      *samples++ = (s32)((dry * orig + sum) * (0.6f * FULL_SCALE));
    }
  }
}

void ReverbHIFree(_SND_REVHI_WORK *rv) {
  u8 i;

  for (i = 0; i < 9; ++i) {
    DLdelete(&rv->AP[i]);
  }
  for (i = 0; i < 9; ++i) {
    DLdelete(&rv->C[i]);
  }
  if (rv->preDelayTime != 0) {
    for (i = 0; i < 3; ++i) {
      salFree(rv->preDelayLine[i]);
    }
  }
}
