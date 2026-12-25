#include "Musyx.h"

enum { kStatePlaying = 1 };

/* As an unsigned factor with 15 bits after the point. */
enum { kOne = 1 << 15 };

/* $AC1.M = value; stores it at $AR2 */
#define ADD_TARGET(member)                                                                         \
  do {                                                                                             \
    uint16_t address DSP_REG("AC1.M");                                                             \
    address = ADDRESS_OF(member);                                                                  \
    DspStoreIncrement(DSP_AR2, DSP_AC1M);                                                          \
  } while (0)

/* Loads the entry of a table in program memory whose index is in $AC0.M. */
#define LOOK_UP(table)                                                                             \
  do {                                                                                             \
    uint16_t address DSP_REG("AC0.M");                                                             \
    uint16_t entry DSP_REG("AR3");                                                                 \
    DspLoadAddress(DSP_AC1M, table);                                                               \
    DspAddOther(DSP_ACC0);                                                                         \
    entry = address;                                                                               \
    DspLoadProgram(DSP_ACC0, DSP_AR3);                                                             \
  } while (0)

/* Calls the function whose address is in a variable. */
#define CALL(variable)                                                                             \
  do {                                                                                             \
    uint16_t function DSP_REG("AR3");                                                              \
    function = variable;                                                                           \
    DspCallAt(DSP_AR3);                                                                            \
  } while (0)

#if MUSY_VERSION >= MUSY_VERSION_CHECK(2, 0, 1)
enum {
  kMainMixerBits = 4,
  kAuxMixerBits = 5,

  kMainMixerMask = (1 << kMainMixerBits) - 1,
  kAuxMixerMask = (1 << kAuxMixerBits) - 1,
  kAuxAMixerShift = kMainMixerBits,
  kAuxBMixerShift = kAuxAMixerShift + kAuxMixerBits,
};

STEP ChooseMixers(void) {
  uint16_t mixer DSP_REG("AC0.M");
  uint16_t address DSP_REG("AC0.M");
  uint16_t function DSP_REG("AC0.M");
  uint16_t mask DSP_REG("AX0.H");
  uint16_t entry DSP_REG("AR3");

  mixer = gWork.voice.mixer;
  mask = kMainMixerMask;
  DspLoadAddress(DSP_AC1M, kMixers);
  DspAndRegister(DSP_ACC0, DSP_AX0H);
  DspAddOther(DSP_ACC0);
  entry = address;
  DspLoadProgram(DSP_ACC0, DSP_AR3);
  gWork.state.mix = function;

  mixer = gWork.voice.mixer;
  mask = kAuxMixerMask;
  DspLoadAddress(DSP_AC1M, kAuxAMixers);
  DspArithmeticShiftRight(DSP_ACC0, kAuxAMixerShift);
  DspAndRegister(DSP_ACC0, DSP_AX0H);
  DspAddOther(DSP_ACC0);
  entry = address;
  DspLoadProgram(DSP_ACC0, DSP_AR3);
  gWork.state.mixAuxA = function;

  mixer = gWork.voice.mixer;
  DspLoadAddress(DSP_AC1M, kAuxBMixers);
  DspArithmeticShiftRight(DSP_ACC0, kAuxBMixerShift);
  DspAddOther(DSP_ACC0);
  entry = address;
  DspLoadProgram(DSP_ACC0, DSP_AR3);
  gWork.state.mixAuxB = function;
}
#else
STEP ChooseMixers(void) {
  uint16_t mixer DSP_REG("AC0.M");
  uint16_t function DSP_REG("AC0.M");

  mixer = gWork.voice.mixer;
  LOOK_UP(kMixers);
  gWork.state.mix = function;
}
#endif

/* Loads the voice whose address is already set, and what it needs. */
STEP PrepareVoice(void) {
  uint16_t targets DSP_REG("AR2");
  uint16_t updatesHigh DSP_REG("AC0.M");
  uint16_t index DSP_REG("AC0.M");
  uint16_t function DSP_REG("AC0.M");
  uint16_t filter DSP_REG("AC0.M");
  uint16_t isDelayed DSP_REG("AC0.M");
  uint16_t updatesLow DSP_REG("AC1.M");

  START_DMA(DSP_TO_DATA, ADDRESS_OF(voice), SIZE_OF(voice));

  targets = ADDRESS_OF(state.targets);
  ADD_TARGET(main.left);
  ADD_TARGET(main.right);
  ADD_TARGET(main.surround);
  ADD_TARGET(auxA.left);
  ADD_TARGET(auxA.right);
  ADD_TARGET(auxA.surround);
  ADD_TARGET(auxB.left);
  ADD_TARGET(auxB.right);
  ADD_TARGET(auxB.surround);
  WaitForDma();

  updatesHigh = gWork.voice.updates.data[0];
  updatesLow = gWork.voice.updates.data[1];
  SET_MAIN_MEMORY(updatesHigh, updatesLow);
  START_DMA(DSP_TO_DATA, ADDRESS_OF(updates), SIZE_OF(updates));

  DspClear(DSP_ACC0);
  DspClear(DSP_ACC1);
  index = gWork.voice.source;
  LOOK_UP(kSources);
  gWork.state.source = function;
  index = gWork.voice.coefficients;
  LOOK_UP(kFilters);
  gWork.state.filter = filter;
  ChooseMixers();

  DspClear(DSP_ACC0);
  isDelayed = gWork.voice.delay.isOn;
  DspTest(DSP_ACC0);
}

/* Left and right start inside the last block, which is loaded. */
STEP PlaceWithDelay(void) {
  uint16_t place DSP_REG("AC1.M");
  uint16_t address DSP_REG("AC0.M");

  /* BUG: this is only set when the voice plays. If it is silent for the whole frame, the last block
   * of the voice before it is stored as its own. */
#if MUSY_FIX_DSP_BUGS
  address = ADDRESS_OF(before);
  gWork.state.lastBlock = address;
#endif

  DspClear(DSP_ACC1);
  place = gWork.voice.delay.left;
  DspAddConstant(DSP_ACC1, ADDRESS_OF(before));
  gWork.state.left = place;
  place = gWork.voice.delay.right;
  DspAddConstant(DSP_ACC1, ADDRESS_OF(before));
  gWork.state.right = place;
  place = ADDRESS_OF(samples);
  gWork.state.block = place;
  gWork.state.center = place;
  WaitForDma();

  address = gWork.voice.delay.buffer[0];
  gDmaMainMemoryHigh = address;
  address = gWork.voice.delay.buffer[1];
  gDmaMainMemoryLow = address;
  START_DMA(DSP_TO_DATA, ADDRESS_OF(before), SIZE_OF(before));
  WaitForDma();
}

STEP PlaceWithoutDelay(void) {
  uint16_t place DSP_REG("AC1.M");

  place = ADDRESS_OF(samples);
  gWork.state.block = place;
  gWork.state.left = place;
  gWork.state.right = place;
  gWork.state.center = place;
  WaitForDma();
}

/* Parameters: the address of the first voice. */
void LoadVoice(void) {
  uint16_t addressHigh DSP_REG("AC0.M");
  uint16_t addressLow DSP_REG("AC1.M");

  DspClear(DSP_ACC0);
  DspClear(DSP_ACC1, DspWithLoad(DSP_AC0M, DSP_AR0));
  DspUse16Bits(DspWithLoad(DSP_AC1M, DSP_AR0));
  SET_MAIN_MEMORY(addressHigh, addressLow);
  PrepareVoice();
  if (DspIsNotZero()) {
    PlaceWithDelay();
    GO_TO NextCommand();
  }

  PlaceWithoutDelay();
  GO_TO NextCommand();
}

/* Makes the changes for this block, if there are any. $AR0 is at their number, and $AR1 at them. */
STEP ApplyUpdates(void) {
  uint16_t start DSP_REG("AC1.M");
  uint16_t address DSP_REG("AC0.M");
  uint16_t to DSP_REG("AR2");
  uint16_t state DSP_REG("AR3");

  DspClear(DSP_ACC0, DspWithLoad(DSP_AX0H, DSP_AR0));
  start = ADDRESS_OF(voice);
  DspBeginLoop(DSP_AX0H);
  DspLoadIncrement(DSP_AC0M, DSP_AR1);
  DspAddOther(DSP_ACC0, DspWithLoad(DSP_AX1L, DSP_AR1));
  to = address;
  DspStore(DSP_AR2, DSP_AX1L);
  DspEndLoop();

  state = ADDRESS_OF(state.nextUpdate);
  DspStoreIncrement(DSP_AR3, DSP_AR1);
  DspStoreIncrement(DSP_AR3, DSP_AR0);
}

/* Writes the volume of the envelope for every sample to the scratch memory. The two accumulators
 * have those for even and odd samples, and take two steps at once. */
STEP ComputeEnvelope(void) {
  uint16_t delta DSP_REG("AC0.M");
  uint16_t volume DSP_REG("AC0.M");
  uint16_t nextVolume DSP_REG("AC1.M");
  uint16_t firstVolume DSP_REG("AX0.L");
  uint16_t one DSP_REG("AX0.L");
  uint16_t volumes DSP_REG("AR0");

#define ENVELOPE_STEP(accumulator, volume)                                                         \
  DspMultiplyRegistersAddLast(DSP_AX0L, DSP_AX1H, accumulator, DspWithStore(DSP_AR0, volume));

  DspUse16Bits();
  DspDoubleProducts();
  DspClear(DSP_ACC0);
  DspClear(DSP_ACC1);
  delta = gWork.voice.envelope.delta;
  nextVolume = gWork.voice.envelope.volume;
  firstVolume = nextVolume;
  DspAddOther(DSP_ACC1);
  DspArithmeticShiftLeft(DSP_ACC0, 1);
  DspUnsignedLowHalves(DspWithMove(DSP_AX1H, DSP_AC0M));
  volume = firstVolume;

  one = kOne;
  volumes = ADDRESS_OF(scratch);
  DspMultiplyRegisters(DSP_AX0L, DSP_AX1H, DspWithStore(DSP_AR0, DSP_AC0M));
  ENVELOPE_STEP(DSP_ACC0, DSP_AC1M)
  REPEAT_15(ENVELOPE_STEP(DSP_ACC1, DSP_AC0M) ENVELOPE_STEP(DSP_ACC0, DSP_AC1M))
  gWork.voice.envelope.volume = volume;
#undef ENVELOPE_STEP
}

/* Multiplies the block with that. */
STEP ApplyEnvelope(void) {
  uint16_t volumes DSP_REG("AR0");
  uint16_t from DSP_REG("AR1");
  uint16_t to DSP_REG("AR3");

#define TWO_SAMPLES                                                                                \
  DspMultiplyPairMoveLast(DSP_AX1, DSP_ACC0, DspWithLoad(DSP_AX0H, DSP_AR1));                      \
  DspOnlyParallel(DspWithLoadStore(DSP_AX0L, DSP_ACC0));                                           \
  DspMultiplyPairMoveLast(DSP_AX0, DSP_ACC1, DspWithLoad(DSP_AX1H, DSP_AR1));                      \
  DspOnlyParallel(DspWithLoadStore(DSP_AX1L, DSP_ACC1));

  DspUse40Bits();
  volumes = ADDRESS_OF(scratch);
  from = gWork.state.center;
  to = from;
  DspLoadIncrement(DSP_AX0H, DSP_AR1);
  DspLoadIncrement(DSP_AX0L, DSP_AR0);
  DspMultiplyPair(DSP_AX0, DspWithLoad(DSP_AX1H, DSP_AR1));
  DspLoadIncrement(DSP_AX1L, DSP_AR0);
  REPEAT_15(TWO_SAMPLES)
  DspMultiplyPairMoveLast(DSP_AX1, DSP_ACC0);
  DspMoveProduct(DSP_ACC1, DspWithStore(DSP_AR3, DSP_AC0M));
  DspStoreIncrement(DSP_AR3, DSP_AC1M);
#undef TWO_SAMPLES
}

#if MUSY_VERSION >= MUSY_VERSION_CHECK(2, 0, 1)
/* Every result is the sum of the new sample and the last result, each with a factor. */
STEP ApplyLowPass(void) {
  uint16_t isOn DSP_REG("AC0.M");
  uint16_t last DSP_REG("AC0.M");
  uint16_t result DSP_REG("AC0.M");
  uint16_t nextResult DSP_REG("AC1.M");
  uint16_t lastResult DSP_REG("AX0.H");
  uint16_t to DSP_REG("AR0");
  uint16_t from DSP_REG("AR1");
  uint16_t factors DSP_REG("AR3");
  uint16_t step DSP_REG("IX3");

  DspClear(DSP_ACC0);
  isOn = gWork.voice.lowPass.isOn;
  PAUSE();
  DspTest(DSP_ACC0);
  if (DspIsNotZero()) {
    DspUnsignedLowHalves();
    DspUse40Bits();
    DspDoubleProducts();
    to = gWork.state.center;
    from = gWork.state.center;
    factors = ADDRESS_OF(voice.lowPass.input);
    step = -1; /* back to the first factor */
    last = gWork.voice.lowPass.last;

    DspOnlyParallel(DspWithLoads(DSP_AX0H, DSP_AX1L, DSP_AR1));
    DspMultiplyRegisters(DSP_AX0H, DSP_AX1L, DspWithLoadStep(DSP_AX1L, DSP_AR3));
    lastResult = last;
    DspAddRegisterProduct(DSP_AX0H, DSP_AX1L, DspWithLoads(DSP_AX0H, DSP_AX1L, DSP_AR1));
    DspMultiplyRegistersMoveLast(DSP_AX0H, DSP_AX1L, DSP_ACC0, DspWithLoadStep(DSP_AX1L, DSP_AR3));
    lastResult = result;
    DspAddRegisterProduct(DSP_AX0H, DSP_AX1L, DspWithLoads(DSP_AX0H, DSP_AX1L, DSP_AR1));

    DspBeginLoopTimes(kBlockSamples / 2 - 1);
    DspMultiplyRegistersMoveLast(DSP_AX0H, DSP_AX1L, DSP_ACC1,
                                 DspWithStoreLoadStepSecond(DSP_ACC0, DSP_AX1L));
    lastResult = nextResult;
    DspAddRegisterProduct(DSP_AX0H, DSP_AX1L, DspWithLoads(DSP_AX0H, DSP_AX1L, DSP_AR1));
    DspMultiplyRegistersMoveLast(DSP_AX0H, DSP_AX1L, DSP_ACC0,
                                 DspWithStoreLoadStepSecond(DSP_ACC1, DSP_AX1L));
    lastResult = result;
    DspAddRegisterProduct(DSP_AX0H, DSP_AX1L, DspWithLoads(DSP_AX0H, DSP_AX1L, DSP_AR1));
    DspEndLoop();

    DspMultiplyRegistersMoveLast(DSP_AX0H, DSP_AX1L, DSP_ACC1,
                                 DspWithStoreLoadStepSecond(DSP_ACC0, DSP_AX1L));
    DspStoreIncrement(DSP_AR0, DSP_AC1M);
    gWork.voice.lowPass.last = nextResult;
  }
}

STEP Mix(void) {
  uint16_t function DSP_REG("AR3");

  function = gWork.state.mix;
  DspDoubleProducts();
  DspCallAt(DSP_AR3);
  function = gWork.state.mixAuxA;
  DspDoubleProducts();
  DspCallAt(DSP_AR3);
  function = gWork.state.mixAuxB;
  DspDoubleProducts();
  DspCallAt(DSP_AR3);
}
#else
STEP ApplyLowPass(void) {}

STEP Mix(void) {
  uint16_t function DSP_REG("AR3");

  function = gWork.state.mix;
  DspUse40Bits();
  DspUnsignedLowHalves();
  DspDoubleProducts();
  DspCallAt(DSP_AR3);
}
#endif

/* Moves the delay of one side by a sample towards its target, and finds the next block for it. */
#define MOVE_DELAY(delay, target, block)                                                           \
  do {                                                                                             \
    uint16_t now DSP_REG("AC0.M");                                                                 \
    uint16_t place DSP_REG("AC0.M");                                                               \
    uint16_t goal DSP_REG("AC1.M");                                                                \
    uint16_t center DSP_REG("AC1.M");                                                              \
    DspClear(DSP_ACC0);                                                                            \
    DspClear(DSP_ACC1);                                                                            \
    now = delay;                                                                                   \
    goal = target;                                                                                 \
    DspCompare();                                                                                  \
    if (DspIsGreater()) {                                                                          \
      DspDecrementMiddle(DSP_ACC0);                                                                \
    } else if (DspIsNotZero()) {                                                                   \
      DspIncrementMiddle(DSP_ACC0);                                                                \
    }                                                                                              \
                                                                                                   \
    delay = now;                                                                                   \
    center = gWork.state.center;                                                                   \
    DspAddShortConstant(DSP_ACC1, -kBlockSamples);                                                 \
    DspAddOther(DSP_ACC0);                                                                         \
    block = place;                                                                                 \
  } while (0)

STEP MoveToNextBlock(void) {
  uint16_t isDelayed DSP_REG("AC0.M");
  uint16_t place DSP_REG("AC0.M");

  DspClear(DSP_ACC0);
  isDelayed = gWork.voice.delay.isOn;
  DspTest(DSP_ACC0);
  if (DspIsNotZero()) {
    place = gWork.state.block;
    gWork.state.center = place;
    MOVE_DELAY(gWork.voice.delay.left, gWork.voice.delay.targetLeft, gWork.state.left);
    MOVE_DELAY(gWork.voice.delay.right, gWork.voice.delay.targetRight, gWork.state.right);
  } else {
    place = gWork.state.block;
    gWork.state.left = place;
    gWork.state.right = place;
    gWork.state.center = place;
  }
}

/* Adds the size of a block to all nine targets. */
STEP MoveTargets(void) {
  enum { kBlockWords = kBlockSamples * sizeof(Sum) / sizeof(uint16_t) };
  uint16_t zero DSP_REG("AC0.M");
  uint16_t blockWords DSP_REG("AC0.M");
  uint16_t unused DSP_REG("AC1.M");
  uint16_t from DSP_REG("AR0");
  uint16_t to DSP_REG("AR3");
  uint16_t product DSP_REG("PROD.M1");
  uint16_t productCarry DSP_REG("PROD.M2");

  DspClear(DSP_ACC0);
  DspUse16Bits();
  DspClearProduct();
  DspClear(DSP_ACC1);
  productCarry = zero;
  DspLoadShortConstant(DSP_AC0M, kBlockWords);
  product = blockWords;

  to = ADDRESS_OF(state.targets);
  from = to;
  unused = product;
  DspLoadIncrement(DSP_AX0H, DSP_AR0);
  DspAddPairToProductRounded(DSP_ACC0, DSP_AX0, DspWithLoad(DSP_AX1H, DSP_AR0));
  DspAddPairToProductRounded(DSP_ACC1, DSP_AX1, DspWithLoadStore(DSP_AX0H, DSP_ACC0));
  DspAddPairToProductRounded(DSP_ACC0, DSP_AX0, DspWithLoadStore(DSP_AX1H, DSP_ACC1));
  DspAddPairToProductRounded(DSP_ACC1, DSP_AX1, DspWithLoadStore(DSP_AX0H, DSP_ACC0));
  DspAddPairToProductRounded(DSP_ACC0, DSP_AX0, DspWithLoadStore(DSP_AX1H, DSP_ACC1));
  DspAddPairToProductRounded(DSP_ACC1, DSP_AX1, DspWithLoadStore(DSP_AX0H, DSP_ACC0));
  DspAddPairToProductRounded(DSP_ACC0, DSP_AX0, DspWithLoadStore(DSP_AX1H, DSP_ACC1));
  DspAddPairToProductRounded(DSP_ACC1, DSP_AX1, DspWithLoadStore(DSP_AX0H, DSP_ACC0));
  DspAddPairToProductRounded(DSP_ACC0, DSP_AX0, DspWithStore(DSP_AR3, DSP_AC1M));
  DspStoreIncrement(DSP_AR3, DSP_AC0M);
}

/* Stores the last block for the next frame, and the voice. */
STEP StoreVoice(void) {
  uint16_t isDelayed DSP_REG("AC0.M");
  uint16_t bufferHigh DSP_REG("AC0.M");
  uint16_t block DSP_REG("AC0.M");
  uint16_t voiceHigh DSP_REG("AC0.M");
  uint16_t bufferLow DSP_REG("AC0.L");
  uint16_t voiceLow DSP_REG("AC1.M");

  DspUse16Bits();
  DspClear(DSP_ACC0);
  isDelayed = gWork.voice.delay.isOn;
  DspTest(DSP_ACC0);
  if (DspIsNotZero()) {
    bufferHigh = gWork.voice.delay.buffer[0];
    bufferLow = gWork.voice.delay.buffer[1];
    SET_MAIN_MEMORY(bufferHigh, bufferLow);
    DspClear(DSP_ACC0);
    block = gWork.state.lastBlock;
    START_DMA(DSP_FROM_DATA, block, SIZE_OF(before));
    WaitForDma();
  }

  DspClear(DSP_ACC0);
  DspClear(DSP_ACC1);
  voiceHigh = gWork.voice.current[0];
  voiceLow = gWork.voice.current[1];
  SET_MAIN_MEMORY(voiceHigh, voiceLow);
  START_DMA(DSP_FROM_DATA, ADDRESS_OF(voice), SIZE_OF(voice));
  WaitForDma();
}

/* Mixes the voice that is loaded, and all that follow it. */
void ProcessVoices(void) {
  uint16_t list DSP_REG("AR0");
  uint16_t counts DSP_REG("AR0");
  uint16_t changes DSP_REG("AR1");
  uint16_t blocksLeft DSP_REG("AC0.M");
  uint16_t state DSP_REG("AC0.M");
  uint16_t block DSP_REG("AC0.M");
  uint16_t nextHigh DSP_REG("AC0.M");
  uint16_t nextLow DSP_REG("AC0.L");
  uint16_t saved DSP_REG("AR3");

  for (;;) {
    DspUse16Bits();
    gWork.state.command = list;
    counts = ADDRESS_OF(voice.updates.counts);
    changes = ADDRESS_OF(updates);
    DspLoadShortConstant(DSP_AC0M, kBlocks);
    gWork.state.blocksLeft = blocksLeft;
    DspClear(DSP_ACC1);

    do {
      ApplyUpdates();
      state = gWork.voice.state;
      DspCompareShortConstant(DSP_ACC0, kStatePlaying);
      if (DspIsNotZero()) {
        __asm__ volatile(""); /* keeps the jump on its own */
      } else {
        block = gWork.state.block;
        gWork.state.lastBlock = block;
        CALL(gWork.state.source);
        ComputeEnvelope();
        ApplyEnvelope();
        ApplyLowPass();
        Mix();
        MoveToNextBlock();
      }

      MoveTargets();

      saved = ADDRESS_OF(state.blocksLeft);
      DspClear(DSP_ACC0);
      DspClear(DSP_ACC1, DspWithLoad(DSP_AC0M, DSP_AR3));
      DspLoadIncrement(DSP_AR1, DSP_AR3);
      DspLoadIncrement(DSP_AR0, DSP_AR3);
      DspDecrementMiddle(DSP_ACC0);
      gWork.state.blocksLeft = blocksLeft;
    } while (DspIsNotZero());

    StoreVoice();

    DspClear(DSP_ACC0);
    nextHigh = gWork.voice.next[0];
    nextLow = gWork.voice.next[1];
    DspTest(DSP_ACC0);
    if (DspIsZero()) {
      list = gWork.state.command;
      GO_TO NextCommand();
    }

    SET_MAIN_MEMORY(nextHigh, nextLow);
    PrepareVoice();
    if (DspIsNotZero()) {
      PlaceWithDelay();
      list = gWork.state.command;
      continue;
    }

    PlaceWithoutDelay();
    list = gWork.state.command;
  }
}
