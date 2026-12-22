#include "Musyx.h"

/* Mails for the CPU that say where something went wrong. */
enum {
  kStackMail = 0xecc0,
  kInterrupt2Mail = 0xfeed,
};

/* Only ACC0 is changed, so that is all they keep. */
#define SAVE_ACCUMULATOR()                                                                         \
  do {                                                                                             \
    uint16_t stack DSP_REG("ST1");                                                                 \
    uint16_t low DSP_REG("AC0.L");                                                                 \
    uint16_t middle DSP_REG("AC0.M");                                                              \
    stack = low;                                                                                   \
    stack = middle;                                                                                \
  } while (0)
#define RESTORE_ACCUMULATOR()                                                                      \
  do {                                                                                             \
    uint16_t stack DSP_REG("ST1");                                                                 \
    uint16_t low DSP_REG("AC0.L");                                                                 \
    uint16_t middle DSP_REG("AC0.M");                                                              \
    middle = stack;                                                                                \
    low = stack;                                                                                   \
  } while (0)

/* The address that the interrupt came from. */
#define LOAD_RETURN_ADDRESS()                                                                      \
  do {                                                                                             \
    uint16_t stack DSP_REG("ST0");                                                                 \
    uint16_t address DSP_REG("AC0.M");                                                             \
    address = stack;                                                                               \
    stack = address;                                                                               \
  } while (0)

/* Samples that are not looped stop at their end. */
#define TEST_IF_LOOPED()                                                                           \
  do {                                                                                             \
    uint16_t isLooped DSP_REG("AC0.M");                                                            \
    DspClear(DSP_ACC0);                                                                            \
    isLooped = gWork.voice.isLooped;                                                               \
    DspCompareShortConstant(DSP_ACC0, true);                                                       \
  } while (0)
#define STOP_VOICE()                                                                               \
  do {                                                                                             \
    uint16_t state DSP_REG("AC0.M");                                                               \
    DspLoadShortConstant(DSP_AC0M, 0);                                                             \
    gWork.voice.state = state;                                                                     \
  } while (0)

#define TEST_IF_STREAM()                                                                           \
  do {                                                                                             \
    uint16_t loopType DSP_REG("AC0.M");                                                            \
    DspClear(DSP_ACC0);                                                                            \
    loopType = gWork.voice.loopType;                                                               \
    DspCompareShortConstant(DSP_ACC0, true);                                                       \
  } while (0)
#define COUNT_LOOP()                                                                               \
  do {                                                                                             \
    uint16_t count DSP_REG("AC0.L");                                                               \
    DspClear(DSP_ACC0);                                                                            \
    count = gWork.voice.loopCount;                                                                 \
    DspIncrement(DSP_ACC0);                                                                        \
    gWork.voice.loopCount = count;                                                                 \
    DspClear(DSP_ACC0);                                                                            \
  } while (0)

void OnStackOverflow(void) {
  uint16_t address DSP_REG("AC0.M");

  DspUse16Bits();
  gMailToCpuHigh = kStackMail;
  LOAD_RETURN_ADDRESS();
  gMailToCpuLow = address;
  WAIT_FOR_CPU_TO_READ();
  DspNop();
  DspNop();
  DspNop();
  DspReturnFromInterrupt();
}

void OnInterrupt2(void) {
  uint16_t high DSP_REG("AC0.H");
  uint16_t middle DSP_REG("AC0.M");
  uint16_t address DSP_REG("AC0.M");
  uint16_t low DSP_REG("AC0.L");

  DspUse16Bits();
  gWork.state.saved[0] = high;
  gWork.state.saved[1] = middle;
  gWork.state.saved[2] = low;
  LOAD_RETURN_ADDRESS();
  gMailToCpuHigh = kInterrupt2Mail;
  gMailToCpuLow = address;
  WAIT_FOR_CPU_TO_READ();
  high = gWork.state.saved[0];
  middle = gWork.state.saved[1];
  low = gWork.state.saved[2];
  DspNop();
  DspNop();
  DspNop();
  DspNop();
  DspReturnFromInterrupt();
}

void OnReadEnd(void) {
  DspUse16Bits();
  SAVE_ACCUMULATOR();
  TEST_IF_LOOPED();
  if (DspIsNotZero()) {
    STOP_VOICE();
  }

#if MUSY_VERSION >= MUSY_VERSION_CHECK(2, 0, 3)
  TEST_IF_STREAM();
  if (DspIsNotZero()) {
    DspClear(DSP_ACC0);
    RESTORE_ACCUMULATOR();
    DspReturnFromInterrupt();
  }

  COUNT_LOOP();
#endif
  RESTORE_ACCUMULATOR();
  DspReturnFromInterrupt();
}

void OnWriteEnd(void) {
  DspNop();
  DspNop();
  DspNop();
  DspNop();
  DspNop();
  DspReturnFromInterrupt();
}

/* The ADPCM decoder needs what it knew at the start of the loop. A stream goes on with what comes
 * after it, so there only the scale changes. */
void OnSampleEnd(void) {
  uint16_t scale DSP_REG("AC0.M");
  uint16_t lastSample DSP_REG("AC0.M");
  uint16_t sampleBefore DSP_REG("AC0.M");

  DspUse16Bits();
  SAVE_ACCUMULATOR();
  TEST_IF_LOOPED();
  if (DspIsNotZero()) {
    STOP_VOICE();
    RESTORE_ACCUMULATOR();
    DspReturnFromInterrupt();
  }

  TEST_IF_STREAM();
  if (DspIsNotZero()) {
    scale = gWork.voice.loop.predictorScale;
    gAdpcmPredictorScale = scale;
    lastSample = gWork.voice.loop.lastSample;
    gAdpcmLastSample = lastSample;
    sampleBefore = gWork.voice.loop.sampleBefore;
    gAdpcmSampleBefore = sampleBefore;
    RESTORE_ACCUMULATOR();
    DspReturnFromInterrupt();
  }

  scale = gWork.voice.loop.predictorScale;
  gAdpcmPredictorScale = scale;
  lastSample = gAdpcmLastSample;
  gAdpcmLastSample = lastSample; /* writing it continues the decoder */
  sampleBefore = gAdpcmSampleBefore;
  gAdpcmSampleBefore = sampleBefore;
  COUNT_LOOP();
  RESTORE_ACCUMULATOR();
  DspReturnFromInterrupt();
}

void OnInterrupt6(void) {
  DspNop();
  DspNop();
  DspNop();
  DspNop();
  DspNop();
  DspReturnFromInterrupt();
}

void OnCpuMail(void) {
  DspNop();
  DspNop();
  DspNop();
  DspNop();
  DspReturnFromInterrupt();
}
