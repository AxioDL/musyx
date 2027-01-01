// Plays a sound effect with the DSP backend: one sample, looped, at its own pitch.
#include "musyx/pc_dsp.h"
#include "musyx/aramdma.h"
#include "musyx/musyx.h"
#include "musyx/synth.h"
#include "musyx/synthdata.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#define CHECK(condition)                                                                           \
  do {                                                                                             \
    if (!(condition)) {                                                                            \
      fprintf(stderr, "%s:%d: %s\n", __FILE__, __LINE__, #condition);                              \
      exit(1);                                                                                     \
    }                                                                                              \
  } while (0)

#define EFFECT_ID 1
#define MACRO_ID 2
#define SAMPLE_ID 3
#define CURVE_ID 4
#define SAMPLE_LENGTH 320
#define SAMPLE_KEY 60
#define SAMPLE_VALUE 8000
#define MACRO_START_SAMPLE 0x10
#define MACRO_WAIT 0x04
#define MACRO_END 0x00
#define WAIT_KEY_OFF (1 << 8) // ends the wait, without such a condition an endless one is skipped
#define WAIT_FOREVER 0xFFFFu
#define CENTER 64
#define NUM_BLOCKS 20

static unsigned ticks;
static void countTick(void) { ++ticks; }

static s32 peak(const s16 *block) {
  s32 result = 0;
  for (u32 i = 0; i < SND_PC_DSP_BLOCK_SAMPLES; ++i) {
    s32 value = block[i] < 0 ? -block[i] : block[i];
    result = value > result ? value : result;
  }
  return result;
}

static s32 renderPeak(u32 blocks) {
  s16 block[SND_PC_DSP_BLOCK_SAMPLES];
  s32 result = 0;
  for (u32 i = 0; i < blocks; ++i) {
    sndPCDspRender(block);
    s32 value = peak(block);
    result = value > result ? value : result;
  }
  return result;
}

int main(void) {
  SND_HOOKS hooks = {malloc, free};
  sndSetHooks(&hooks);
  CHECK(sndInit(16, 16, 16, 1, 0, 0x100000) == 0);
  sndVolume(127, 0, SND_ALL_VOLGROUPS);
  sndPCDspSetTickHandler(countTick);
  CHECK(renderPeak(NUM_BLOCKS) == 0);
  CHECK(ticks == NUM_BLOCKS * 5); // one each millisecond
  CHECK(sndGetActiveVoices() == 0);

  static s16 wave[SAMPLE_LENGTH];
  for (u32 i = 0; i < SAMPLE_LENGTH; ++i) {
    wave[i] = i % 64 < 32 ? SAMPLE_VALUE : -SAMPLE_VALUE;
  }
  static SDIR_DATA directory[2];
  directory[0].id = SAMPLE_ID;
  directory[0].addr = wave;
  directory[0].header.info = SAMPLE_KEY << 24 | 32000;
  directory[0].header.length = SAMPLE_TYPE_PCM16 << 24 | SAMPLE_LENGTH;
  directory[0].header.loopLength = SAMPLE_LENGTH;
  directory[1].id = 0xFFFF;
  CHECK(dataInsertSDir(directory, NULL));
  CHECK(dataAddSampleReference(SAMPLE_ID, dataARAMGetInfo()));
  CHECK(memcmp(aramBase + (size_t)directory[0].addr, wave, sizeof(wave)) == 0);

  static u32 macro[][2] = {
      {
          MACRO_START_SAMPLE | SAMPLE_ID << 8,
          0,
      },
      {
          MACRO_WAIT | WAIT_KEY_OFF,
          WAIT_FOREVER << 16,
      },
      {
          MACRO_END,
          0,
      },
  };
  CHECK(dataInsertMacro(MACRO_ID, macro));
  static FX_TAB effect = {EFFECT_ID, MACRO_ID, 1, 1, 127, CENTER, SAMPLE_KEY, 0};
  CHECK(dataInsertFX(0, &effect, 1));

  SND_VOICEID voice = sndFXStartEx(EFFECT_ID, 127, CENTER, 0);
  CHECK(voice != SND_ID_ERROR);
  CHECK(renderPeak(NUM_BLOCKS) > SAMPLE_VALUE / 8);
  CHECK(sndGetActiveVoices() == 1);
  CHECK(sndPCDspGetLoad() > 0.f && sndPCDspGetLoad() < 1.f);

  // An editor replaces an object by inserting it again
  static u8 curves[2][128];
  CHECK(dataInsertCurve(CURVE_ID, curves[0]) && dataGetCurve(CURVE_ID) == curves[0]);
  CHECK(dataInsertCurve(CURVE_ID, curves[1]) && dataGetCurve(CURVE_ID) == curves[1]);

  synthPanic();
  renderPeak(NUM_BLOCKS);
  CHECK(sndGetActiveVoices() == 0);
  CHECK(renderPeak(NUM_BLOCKS) == 0);
  sndPCDspSetTickHandler(NULL);
  sndQuit();
  return 0;
}
