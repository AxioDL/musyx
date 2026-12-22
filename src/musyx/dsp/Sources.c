#include "Musyx.h"

/* Gives the next word at $AR2 to a port. */
#define LOAD_PORT(port)                                                                            \
  do {                                                                                             \
    uint16_t word DSP_REG("AC0.M");                                                                \
    DspLoadIncrement(DSP_AC0M, DSP_AR2);                                                           \
    port = word;                                                                                   \
  } while (0)

/* Continues the sample where the last block ended. Afterwards $AR2 is at the resampler's state. */
STEP SetUpAccelerator(void) {
  uint16_t from DSP_REG("AR2");

  from = ADDRESS_OF(voice.accelerator);
  LOAD_PORT(gAcceleratorFormat);
  LOAD_PORT(gAcceleratorStartHigh);
  LOAD_PORT(gAcceleratorStartLow);
  LOAD_PORT(gAcceleratorEndHigh);
  LOAD_PORT(gAcceleratorEndLow);
  LOAD_PORT(gAcceleratorCurrentHigh);
  LOAD_PORT(gAcceleratorCurrentLow);
  LOAD_PORT(gCoefficients[0]);
  LOAD_PORT(gCoefficients[1]);
  LOAD_PORT(gCoefficients[2]);
  LOAD_PORT(gCoefficients[3]);
  LOAD_PORT(gCoefficients[4]);
  LOAD_PORT(gCoefficients[5]);
  LOAD_PORT(gCoefficients[6]);
  LOAD_PORT(gCoefficients[7]);
  LOAD_PORT(gCoefficients[8]);
  LOAD_PORT(gCoefficients[9]);
  LOAD_PORT(gCoefficients[10]);
  LOAD_PORT(gCoefficients[11]);
  LOAD_PORT(gCoefficients[12]);
  LOAD_PORT(gCoefficients[13]);
  LOAD_PORT(gCoefficients[14]);
  LOAD_PORT(gCoefficients[15]);
  LOAD_PORT(gAcceleratorGain);
  LOAD_PORT(gAdpcmPredictorScale);
  LOAD_PORT(gAdpcmLastSample);
  LOAD_PORT(gAdpcmSampleBefore);
}

/* BUG: the difference of two samples can have 17 bits, but it is limited to 16. Between two samples
 * that are further apart, the results are too close to the first one: halfway from -32000 to 32000
 * is -15616 instead of 0. The fix uses half of it, and products that are doubled, which
 * can be off by one more. TIMING: it takes one more instruction for every result. */
#if MUSY_FIX_DSP_BUGS
#define HALVE_DIFFERENCE(accumulator) DspArithmeticShiftRight(accumulator, 1)
#define SCALE_DIFFERENCES() DspDoubleProducts()
#else
#define HALVE_DIFFERENCE(accumulator) (void)0
#define SCALE_DIFFERENCES() DspKeepProducts()
#endif

/* The registers of both resamplers. */
enum {
  kSampleRegister = DSP_AR1, /* the accelerator's port for samples */
  kSampleBuffer = DSP_AR0,
  kStep = DSP_AR3,
};

/* Decodes a sample. */
#define DECODE()                                                                                   \
  do {                                                                                             \
    DspLoad(DSP_IX3, kSampleRegister);                                                             \
    DspStoreIncrement(kSampleBuffer, DSP_IX3);                                                     \
  } while (0)

#define COPY_LAST_SAMPLE()                                                                         \
  do {                                                                                             \
    DspLoadIncrement(DSP_AC1M, DSP_AR2);                                                           \
    DspStoreIncrement(kSampleBuffer, DSP_AC1M);                                                    \
  } while (0)

STEP LoadLastSamples(void) {
  uint16_t to DSP_REG("AR0");

  to = ADDRESS_OF(scratch);
  COPY_LAST_SAMPLE();
  COPY_LAST_SAMPLE();
  COPY_LAST_SAMPLE();
  DspLoad(DSP_AC1M, DSP_AR2);
  DspStoreIncrement(kSampleBuffer, DSP_AC1M);
}

/* How many samples this block needs from the accelerator: 4 for every result of the first $IX0,
 * which are computed while they are decoded, and $IX1 more. $IX2 is how many results are left then.
 */
STEP CountSamples(void) {
  uint16_t decodedResults DSP_REG("IX0");
  uint16_t part DSP_REG("IX1");
  uint16_t moreSamples DSP_REG("IX1");
  uint16_t moreResults DSP_REG("IX2");
  uint16_t results DSP_REG("AC1.M");
  uint16_t samples DSP_REG("AC1.M");
  uint16_t fraction DSP_REG("AC1.L");
  uint16_t resultsLeft DSP_REG("AC1.L");

  DspMovePair(DSP_ACC1, DSP_AX1);
  DspShiftLeft(DSP_ACC1, kBlockBits); /* the ratio for a block */
  DspAddOther(DSP_ACC1);
  DspShiftRight(DSP_ACC1, kTapBits);
  decodedResults = results;
  part = fraction;
  DspAddShortConstant(DSP_ACC1, -kBlockSamples);
  DspArithmeticShiftRight16(DSP_ACC1);
  DspNegate(DSP_ACC1);
  moreResults = resultsLeft;
  DspClear(DSP_ACC1);
  fraction = part;
  DspShiftLeft(DSP_ACC1, kTapBits);
  moreSamples = samples;
}

/* The accelerator wants a pause after every sample. */
STEP DecodeRest(void) {
  DspBeginLoop(DSP_IX1);
  DECODE();
  DspNop();
  DspNop();
  DspEndLoop();
}

#define KEEP_SAMPLE()                                                                              \
  do {                                                                                             \
    DspLoadDecrement(DSP_AC1M, kSampleBuffer);                                                     \
    DspStoreDecrement(DSP_AR2, DSP_AC1M);                                                          \
  } while (0)
#define KEEP_PORT(port)                                                                            \
  do {                                                                                             \
    uint16_t word DSP_REG("AC1.M");                                                                \
    word = port;                                                                                   \
    DspStoreDecrement(DSP_AR2, DSP_AC1M);                                                          \
  } while (0)

/* Stores the last samples, the fraction in $AC0.L, and where the accelerator is. */
STEP StoreState(void) {
  uint16_t to DSP_REG("AR2");

  KEEP_SAMPLE();
  KEEP_SAMPLE();
  KEEP_SAMPLE();
  KEEP_SAMPLE();
  DspStoreDecrement(DSP_AR2, DSP_AC0L);

  to = ADDRESS_OF(voice.accelerator.sampleBefore);
  KEEP_PORT(gAdpcmSampleBefore);
  KEEP_PORT(gAdpcmLastSample);
  KEEP_PORT(gAdpcmPredictorScale);
  to = ADDRESS_OF(voice.accelerator.current[1]);
  KEEP_PORT(gAcceleratorCurrentLow);
  KEEP_PORT(gAcceleratorCurrentHigh);
}

/* From a fraction of 16 bits to the factors for its position. */
enum {
  kPositionShift = 16 - kPositionBits - kTapBits,
  kPositionMask = (kPositions - 1) * kTaps,
};

/* Every result is made of four samples, with a filter for one of 128 positions between them. First
 * writes which samples and which part of the filter each result needs, while the accelerator
 * decodes the samples. */
void ResampleWithFilter(void) {
  uint16_t mask DSP_REG("AX0.H");
  uint16_t position DSP_REG("AC0.M");
  uint16_t fraction DSP_REG("AC0.L");
  uint16_t part DSP_REG("AC1.M");
  uint16_t port DSP_REG("AR1");
  uint16_t to DSP_REG("AR1");
  uint16_t toSteps DSP_REG("AR3");
  uint16_t fromSteps DSP_REG("AR2");

/* The part of the filter for the fraction in $AC0.L. */
#define FIND_PART()                                                                                \
  do {                                                                                             \
    uint16_t part DSP_REG("AC1.M");                                                                \
    uint16_t fraction DSP_REG("AC0.L");                                                            \
    part = fraction;                                                                               \
    DspShiftRight(DSP_ACC1, kPositionShift);                                                       \
  } while (0)

  uint16_t filter DSP_REG("AX0.L");

  SetUpAccelerator();
  DspSignedLowHalves();
  DspDoubleProducts();
  DspUse16Bits();
  filter = gWork.state.filter;
  DspLoadIncrement(DSP_AX1H, DSP_AR2);
  DspLoadIncrement(DSP_AX1L, DSP_AR2);
  DspClear(DSP_ACC0);
  DspLoadIncrement(DSP_AC0L, DSP_AR2);
  LoadLastSamples();
  CountSamples();

  mask = kPositionMask;
  position = ADDRESS_OF(scratch);
  port = DSP_SAMPLE_ADDRESS;
  toSteps = ADDRESS_OF(steps);
  DspBeginLoop(DSP_IX0);
  DECODE();
  DspAddPair(DSP_ACC0, DSP_AX1);
  part = fraction;
  DECODE();
  DspShiftRight(DSP_ACC1, kPositionShift);
  DspAndRegister(DSP_ACC1, DSP_AX0H);
  DECODE();
  DspAddRegister(DSP_ACC1, DSP_AX0L);
  DspStoreIncrement(kStep, DSP_AC0M);
  DECODE();
  DspStoreIncrement(kStep, DSP_AC1M);
  DspNop();
  DspEndLoop();
  DecodeRest();

  DspDecrementAddress(kStep);
  DspLoad(DSP_AC1M, kStep);
  DspBeginLoop(DSP_IX2);
  DspAddPair(DSP_ACC0, DSP_AX1, DspWithStore(kStep, DSP_AC1M));
  FIND_PART();
  DspAndRegister(DSP_ACC1, DSP_AX0H, DspWithStore(kStep, DSP_AC0M));
  DspAddRegister(DSP_ACC1, DSP_AX0L);
  DspEndLoop();
  DspStoreIncrement(kStep, DSP_AC1M);

  DspDecrementAddress(kSampleBuffer);
  StoreState();

  /* The results, with the samples at $AR0 and the factors at $AR3. */
#define NEXT_RESULT()                                                                              \
  do {                                                                                             \
    DspLoadIncrement(DSP_AR0, DSP_AR2);                                                            \
    DspLoadIncrement(DSP_AR3, DSP_AR2);                                                            \
  } while (0)

  DspUse40Bits();
  to = gWork.state.block;
  fromSteps = ADDRESS_OF(steps);
  NEXT_RESULT();
  DspOnlyParallel(DspWithLoads(DSP_AX0H, DSP_AX1H, DSP_AR0));
  DspMultiplyRegisters(DSP_AX0H, DSP_AX1H, DspWithLoads(DSP_AX0L, DSP_AX1L, DSP_AR0));
  DspBeginLoopTimes(kBlockSamples - 1);
  DspMultiplyRegistersMoveLast(DSP_AX0L, DSP_AX1L, DSP_ACC0,
                               DspWithLoads(DSP_AX0H, DSP_AX1H, DSP_AR0));
  DspMultiplyRegistersAddLast(DSP_AX0H, DSP_AX1H, DSP_ACC0,
                              DspWithLoads(DSP_AX0H, DSP_AX1H, DSP_AR0));
  NEXT_RESULT();
  DspMultiplyRegistersAddLast(DSP_AX0H, DSP_AX1H, DSP_ACC0,
                              DspWithLoads(DSP_AX0H, DSP_AX1H, DSP_AR0));
  DspAddProduct(DSP_ACC0, DspWithLoads(DSP_AX0L, DSP_AX1L, DSP_AR0));
  DspMultiplyRegisters(DSP_AX0H, DSP_AX1H, DspWithStore(DSP_AR1, DSP_AC0M));
  DspEndLoop();
  DspMultiplyRegistersMoveLast(DSP_AX0L, DSP_AX1L, DSP_ACC0,
                               DspWithLoads(DSP_AX0H, DSP_AX1H, DSP_AR0));
  DspMultiplyRegistersAddLast(DSP_AX0H, DSP_AX1H, DSP_ACC0,
                              DspWithLoads(DSP_AX0H, DSP_AX1H, DSP_AR0));
  DspMultiplyRegistersAddLast(DSP_AX0H, DSP_AX1H, DSP_ACC0);
  DspAddProduct(DSP_ACC0);
  DspStoreIncrement(DSP_AR1, DSP_AC0M);
  gWork.state.block = to;
}

#if MUSY_VERSION >= MUSY_VERSION_CHECK(2, 0, 4)

/* Every result is on the line between two samples. Writes the difference of the samples, the
 * fraction and the first sample for each, while the accelerator decodes. As it uses the samples
 * right away, some have to be decoded before the first result. */
void ResampleLinearly(void) {
  uint16_t samplesBefore DSP_REG("IX0");
  uint16_t part DSP_REG("IX0");
  uint16_t decodedResults DSP_REG("IX1");
  uint16_t moreResults DSP_REG("IX2");
  uint16_t samples DSP_REG("AC1.M");
  uint16_t results DSP_REG("AC1.M");
  uint16_t fraction DSP_REG("AC1.L");
  uint16_t resultsLeft DSP_REG("AC1.L");
  uint16_t position DSP_REG("AC0.M");
  uint16_t port DSP_REG("AR1");
  uint16_t toSteps DSP_REG("AR3");
  uint16_t to DSP_REG("AR3");
  uint16_t keptState DSP_REG("AX0.H");
  uint16_t state DSP_REG("AR2");
  uint16_t sample DSP_REG("AR2");
  uint16_t fromSteps DSP_REG("AR0");

  SetUpAccelerator();
  DspSignedLowHalves();
  DspDoubleProducts();
  DspUse40Bits();
  DspLoadIncrement(DSP_AX1H, DSP_AR2);
  DspLoadIncrement(DSP_AX1L, DSP_AR2);
  DspLoadIncrement(DSP_AX0L, DSP_AR2);
  LoadLastSamples();

  DspMovePair(DSP_ACC1, DSP_AX1);
  DspShiftLeft(DSP_ACC1, kBlockBits);
  DspAddPairLow(DSP_ACC1, DSP_AX0L);
  DspShiftRight(DSP_ACC1, kTapBits);
  DspTestAllClear(DSP_ACC1, UINT16_MAX);
  if (DspIsLogicZero()) {
    decodedResults = 0;
    DspShiftLeft(DSP_ACC1, kTapBits);
    samplesBefore = samples;
    moreResults = kBlockSamples;
  } else {
    DspDecrementMiddle(DSP_ACC1);
    decodedResults = results;
    part = fraction;
    DspAddShortConstant(DSP_ACC1, -kBlockSamples);
    DspArithmeticShiftRight16(DSP_ACC1);
    DspNegate(DSP_ACC1);
    moreResults = resultsLeft;
    DspClear(DSP_ACC1);
    fraction = part;
    DspShiftLeft(DSP_ACC1, kTapBits);
    DspAddShortConstant(DSP_ACC1, kTaps);
    samplesBefore = samples;
  }

  position = ADDRESS_OF(scratch) + 2;
  DspAddPairLow(DSP_ACC0, DSP_AX0L);
  port = DSP_SAMPLE_ADDRESS;
  toSteps = ADDRESS_OF(steps);
  keptState = state;
  DspBeginLoop(DSP_IX0);
  DECODE();
  DspNop();
  DspNop();
  DspEndLoop();

  DspBeginLoop(DSP_IX1);
  DECODE();
  DspAddPair(DSP_ACC0, DSP_AX1);
  sample = position;
  DECODE();
  DspLoadIncrement(DSP_AX0L, DSP_AR2);
  DspLoadIncrement(DSP_AC1M, DSP_AR2);
  DECODE();
  DspSubtractRegister(DSP_ACC1, DSP_AX0L);
  HALVE_DIFFERENCE(DSP_ACC1);
  DspStoreIncrement(kStep, DSP_AC1M);
  DECODE();
  DspStoreIncrement(kStep, DSP_AC0L);
  DspStoreIncrement(kStep, DSP_AX0L);
  DspEndLoop();

  DspBeginLoop(DSP_IX2);
  DspAddPair(DSP_ACC0, DSP_AX1);
  sample = position;
  DspLoadIncrement(DSP_AX0L, DSP_AR2);
  DspLoadIncrement(DSP_AC1M, DSP_AR2);
  DspSubtractRegister(DSP_ACC1, DSP_AX0L);
  HALVE_DIFFERENCE(DSP_ACC1);
  DspStoreIncrement(kStep, DSP_AC1M);
  DspStoreIncrement(kStep, DSP_AC0L);
  DspStoreIncrement(kStep, DSP_AX0L);
  DspEndLoop();

  DspDecrementAddress(kSampleBuffer);
  state = keptState;
  StoreState();

  /* The results are stored while the next one is computed. */
#define NEXT_RESULT_LINEAR(accumulator, parallel)                                                  \
  do {                                                                                             \
    DspMultiplyRegisters(DSP_AX0H, DSP_AX1L, DspWithLoad(DSP_AX1H, DSP_AR0));                      \
    DspAddPairToProductRounded(accumulator, DSP_AX1, parallel);                                    \
    DspLoadIncrement(DSP_AX1L, DSP_AR0);                                                           \
  } while (0)

  DspUnsignedLowHalves();
  SCALE_DIFFERENCES();
  DspUse40Bits();
  fromSteps = ADDRESS_OF(steps);
  to = gWork.state.block;
  DspLoadIncrement(DSP_AX0H, DSP_AR0);
  DspLoadIncrement(DSP_AX1L, DSP_AR0);
  NEXT_RESULT_LINEAR(DSP_ACC1, DspWithLoad(DSP_AX0H, DSP_AR0));
  DspBeginLoopTimes(kBlockSamples / 2 - 1);
  NEXT_RESULT_LINEAR(DSP_ACC0, DspWithLoadStore(DSP_AX0H, DSP_ACC1));
  NEXT_RESULT_LINEAR(DSP_ACC1, DspWithLoadStore(DSP_AX0H, DSP_ACC0));
  DspEndLoop();
  DspMultiplyRegisters(DSP_AX0H, DSP_AX1L, DspWithLoad(DSP_AX1H, DSP_AR0));
  DspAddPairToProductRounded(DSP_ACC0, DSP_AX1, DspWithStore(DSP_AR3, DSP_AC1M));
  DspStoreIncrement(DSP_AR3, DSP_AC0M);
  gWork.state.block = to;
}

#else

/* Every result is on the line between two samples. Works like ResampleWithFilter, but only needs
 * the fraction. */
void ResampleLinearly(void) {
  uint16_t to DSP_REG("AR0");
  uint16_t mask DSP_REG("AX0.H");
  uint16_t difference DSP_REG("AX0.H");
  uint16_t position DSP_REG("AC0.M");
  uint16_t distance DSP_REG("AC0.M");
  uint16_t port DSP_REG("AR1");
  uint16_t results DSP_REG("AR1");
  uint16_t toSteps DSP_REG("AR3");
  uint16_t fromSteps DSP_REG("AR2");

  SetUpAccelerator();
  DspSignedLowHalves();
  DspDoubleProducts();
  DspUse16Bits();
  DspLoadIncrement(DSP_AX1H, DSP_AR2);
  DspLoadIncrement(DSP_AX1L, DSP_AR2);
  DspClear(DSP_ACC0);
  DspLoadIncrement(DSP_AC0L, DSP_AR2);

  /* BUG: only the last two samples matter here, so the first two are not stored. But all four are
   * kept for the next block, so after a block with less than two new samples the oldest ones are
   * whatever is before the buffer. That is heard if the voice then changes to a filter. */
#if MUSY_FIX_DSP_BUGS
  LoadLastSamples();
#else
  to = ADDRESS_OF(scratch);
  DspLoadIncrement(DSP_AC1M, DSP_AR2);
  DspLoadIncrement(DSP_AC1M, DSP_AR2);
  COPY_LAST_SAMPLE();
  DspLoad(DSP_AC1M, DSP_AR2);
  DspStoreIncrement(kSampleBuffer, DSP_AC1M);
#endif

  CountSamples();

  mask = kPositionMask; /* not used */
#if MUSY_FIX_DSP_BUGS
  position = ADDRESS_OF(scratch) + 3;
#else
  position = ADDRESS_OF(scratch) + 1;
#endif
  port = DSP_SAMPLE_ADDRESS;
  toSteps = ADDRESS_OF(steps);
  DspBeginLoop(DSP_IX0);
  DECODE();
  DspAddPair(DSP_ACC0, DSP_AX1);
  DspStoreIncrement(kStep, DSP_AC0M);
  DECODE();
  DspStoreIncrement(kStep, DSP_AC0L);
  DspNop();
  DECODE();
  DspNop();
  DspNop();
  DECODE();
  DspNop();
  DspNop();
  DspEndLoop();
  DecodeRest();

  DspBeginLoop(DSP_IX2);
  DspAddPair(DSP_ACC0, DSP_AX1);
  DspStoreIncrement(kStep, DSP_AC0M);
  DspStoreIncrement(kStep, DSP_AC0L);
  DspEndLoop();

  DspDecrementAddress(kSampleBuffer);
  StoreState();

  /* $AR0 is at the second of the two samples. */
  DspUnsignedLowHalves();
  SCALE_DIFFERENCES();
  DspUse40Bits();
  results = gWork.state.block;
  fromSteps = ADDRESS_OF(steps);
  DspClear(DSP_ACC0);
  DspBeginLoopTimes(kBlockSamples);
  DspClear(DSP_ACC1);
  DspLoadIncrement(DSP_AR0, DSP_AR2);
  DspLoadDecrement(DSP_AC0M, DSP_AR0);
  DspLoad(DSP_AX1H, DSP_AR0);
  DspLoadStep(DSP_AX0H, DSP_AR0);
  DspSubtractRegister(DSP_ACC0, DSP_AX0H);
  HALVE_DIFFERENCE(DSP_ACC0);
  difference = distance;
  DspLoadIncrement(DSP_AX1L, DSP_AR2);
  DspMultiplyRegisters(DSP_AX0H, DSP_AX1L);
  DspAddPairToProductRounded(DSP_ACC1, DSP_AX1);
  DspClear(DSP_ACC0, DspWithStore(DSP_AR1, DSP_AC1M));
  DspEndLoop();
  gWork.state.block = results;
}

#endif

#if MUSY_VERSION >= MUSY_VERSION_CHECK(2, 0, 5) && !MUSY_FIX_DSP_BUGS

/* BUG: voices can still choose this, and then play what the last one left in the buffer. */
void CopySamples(void) {}

#else

/* For samples at the rate of the output. */
void CopySamples(void) {
  uint16_t to DSP_REG("AR0");
  uint16_t port DSP_REG("AR1");
  uint16_t toLast DSP_REG("AR2");

#define KEEP(member, port)                                                                         \
  do {                                                                                             \
    uint16_t word DSP_REG("AC1.M");                                                                \
    word = port;                                                                                   \
    gWork.voice.accelerator.member = word;                                                         \
  } while (0)

  SetUpAccelerator();
  to = gWork.state.block;
  port = DSP_SAMPLE_ADDRESS;
  DspBeginLoopTimes(kBlockSamples);
  DspLoad(DSP_IX0, DSP_AR1);
  DspStoreIncrement(DSP_AR0, DSP_IX0);
  DspNop();
  DspNop();
  DspEndLoop();
  gWork.state.block = to;

  toLast = ADDRESS_OF(voice.resampler.samples[kTaps - 1]);
  DspDecrementAddress(DSP_AR0);
  KEEP_SAMPLE();
  KEEP_SAMPLE();
  KEEP_SAMPLE();
  KEEP_SAMPLE();
  DspClear(DSP_ACC1);
  DspStoreDecrement(DSP_AR2, DSP_AC0L);
  KEEP(sampleBefore, gAdpcmSampleBefore);
  KEEP(lastSample, gAdpcmLastSample);
  KEEP(predictorScale, gAdpcmPredictorScale);
  KEEP(current[1], gAcceleratorCurrentLow);
  KEEP(current[0], gAcceleratorCurrentHigh);
}

#endif
