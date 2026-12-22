#include "Musyx.h"

/* Loads sums from two channels at once, from $AR0 or $AR1 and $AR3. */
#define LOAD_SUMS(from)                                                                            \
  do {                                                                                             \
    DspOnlyParallel(DspWithLoads(DSP_AX0H, DSP_AX1H, from));                                       \
    DspOnlyParallel(DspWithLoads(DSP_AX0L, DSP_AX1L, from));                                       \
  } while (0)
#define ADD_SUMS(accumulator, lastHigh, lastLow)                                                   \
  do {                                                                                             \
    DspMovePair(accumulator, DSP_AX1, DspWithStore(DSP_AR2, lastHigh));                            \
    DspAddPair(accumulator, DSP_AX0, DspWithStore(DSP_AR2, lastLow));                              \
  } while (0)
#define SUBTRACT_SUMS(accumulator, lastHigh, lastLow)                                              \
  do {                                                                                             \
    DspMovePair(accumulator, DSP_AX0, DspWithStore(DSP_AR2, lastHigh));                            \
    DspNegate(accumulator);                                                                        \
    DspAddPair(accumulator, DSP_AX1, DspWithStore(DSP_AR2, lastLow));                              \
  } while (0)

/* A channel at `from` to the one at $AR3, with the results at $AR2. They are stored while the next
 * ones are computed. */
#define COMBINE_CHANNELS(from, FIRST, COMBINE)                                                     \
  do {                                                                                             \
    LOAD_SUMS(from);                                                                               \
    FIRST;                                                                                         \
    DspBeginLoopTimes(kFrameSamples / 2 - 1);                                                      \
    LOAD_SUMS(from);                                                                               \
    COMBINE(DSP_ACC1, DSP_AC0M, DSP_AC0L);                                                         \
    LOAD_SUMS(from);                                                                               \
    COMBINE(DSP_ACC0, DSP_AC1M, DSP_AC1L);                                                         \
    DspEndLoop();                                                                                  \
    LOAD_SUMS(from);                                                                               \
    COMBINE(DSP_ACC1, DSP_AC0M, DSP_AC0L);                                                         \
    DspStoreIncrement(DSP_AR2, DSP_AC1M);                                                          \
    DspStoreIncrement(DSP_AR2, DSP_AC1L);                                                          \
  } while (0)

STEP AddChannels(DspRegister from) {
  COMBINE_CHANNELS(
      from,
      {
        DspMovePair(DSP_ACC0, DSP_AX1);
        DspAddPair(DSP_ACC0, DSP_AX0);
      },
      ADD_SUMS);
}

STEP SubtractChannels(DspRegister from) {
  COMBINE_CHANNELS(
      from,
      {
        DspMovePair(DSP_ACC0, DSP_AX0);
        DspNegate(DSP_ACC0);
        DspAddPair(DSP_ACC0, DSP_AX1);
      },
      SUBTRACT_SUMS);
}

#if MUSY_VERSION >= MUSY_VERSION_CHECK(2, 0, 5)

void EncodeSurround(void) { GO_TO NextCommand(); }

#else

/* Filters the surround channel and hides it in the other two: added to the left one, and subtracted
 * from the right one. That is how Dolby Surround decoders expect it.
 *
 * Parameters: where the filter's last samples are, and the address of the surround channel. */
void EncodeSurround(void) {
  enum {
    kFilter = DSP_COEFFICIENT_ROM + 0x6b4,
    kSize = kSurroundTaps * sizeof(uint16_t),
  };
  uint16_t historyHigh DSP_REG("AX1.H");
  uint16_t historyLow DSP_REG("AX1.L");
  uint16_t addressHigh DSP_REG("AC0.M");
  uint16_t addressLow DSP_REG("AC0.L");
  uint16_t keptList DSP_REG("IX0");
  uint16_t list DSP_REG("AR0");
  uint16_t from DSP_REG("AR0");
  uint16_t surround DSP_REG("AR0");
  uint16_t history DSP_REG("AR1");
  uint16_t left DSP_REG("AR1");
  uint16_t toResults DSP_REG("AR2");
  uint16_t right DSP_REG("AR2");
  uint16_t step DSP_REG("IX1");
  uint16_t filter DSP_REG("AR3");
  uint16_t results DSP_REG("AR3");
  uint16_t filterStart DSP_REG("IX3");

/* Puts a new sample in the place of the oldest one, multiplies all with the filter, and loads the
 * next. */
#define FILTER_SAMPLE(lastProduct)                                                                 \
  do {                                                                                             \
    DspClearProduct(DspWithLoadPair(DSP_AX0, DSP_AR1));                                            \
    DspRepeatNextTimes(kSurroundTaps - 2);                                                         \
    DspAddPairProduct(DSP_AX0, DspWithLoadPair(DSP_AX0, DSP_AR1));                                 \
    DspAddPairProduct(DSP_AX0, DspWithLoadPairStepFirst(DSP_AX0, DSP_AR1));                        \
    lastProduct;                                                                                   \
  } while (0)
#define LOAD_NEXT_SAMPLE                                                                           \
  do {                                                                                             \
    DspAddPairProduct(DSP_AX0, DspWithLoad(DSP_AC1M, DSP_AR0));                                    \
    DspMoveProduct(DSP_ACC0, DspWithLoad(DSP_AC1L, DSP_AR0));                                      \
    DspShiftLeft16(DSP_ACC1, DspWithStore(DSP_AR2, DSP_AC0M));                                     \
    DspStore(DSP_AR1, DSP_AC1M);                                                                   \
  } while (0)

  DspUse16Bits();
  READ_ADDRESS();
  START_DMA(DSP_TO_DATA, ADDRESS_OF(surround.history), kSize);
  historyHigh = addressHigh;
  historyLow = addressLow;
  DspClear(DSP_ACC0);
  WAIT_FOR_DMA();

  DspLoadIncrement(DSP_AC0M, DSP_AR0);
  DspLoadIncrement(DSP_AC0L, DSP_AR0);
  SET_MAIN_MEMORY(addressHigh, addressLow);
  START_DMA(DSP_TO_DATA, ADDRESS_OF(main.surround), SIZE_OF(main.surround));
  keptList = list;

  /* The last samples are a circular buffer. */
  from = ADDRESS_OF(main.surround);
  history = gWork.state.surroundPosition;
  step = 0;
  rWrap1 = kSurroundTaps - 1;
  toResults = ADDRESS_OF(surround.result);
  filter = kFilter;
  filterStart = filter;
  DspClear(DSP_ACC0);
  WAIT_FOR_DMA();

  DspUse40Bits();
  DspDoubleProducts(DspWithLoad(DSP_AC1M, DSP_AR0));
  DspSignedLowHalves(DspWithLoad(DSP_AC1L, DSP_AR0));
  DspShiftLeft16(DSP_ACC1);
  DspStore(DSP_AR1, DSP_AC1M);
  FILTER_SAMPLE(LOAD_NEXT_SAMPLE);

  DspBeginLoopTimes(kFrameSamples - 2);
  filter = filterStart;
  FILTER_SAMPLE(LOAD_NEXT_SAMPLE);
  DspEndLoop();

  filter = filterStart;
  FILTER_SAMPLE({
    DspAddPairProduct(DSP_AX0);
    DspMoveProduct(DSP_ACC0);
    DspStoreIncrement(DSP_AR2, DSP_AC0M);
  });
  gWork.state.surroundPosition = history;

  /* As written, the results replace the other channels. */
  surround = ADDRESS_OF(main.surround);
  results = ADDRESS_OF(surround.result);
  left = ADDRESS_OF(main.left);
  right = ADDRESS_OF(main.right);
  rWrap1 = DSP_NO_WRAP;
  DspClear(DSP_ACC1);
  DspClear(DSP_ACC0);
  DspUse40Bits();
  DspBeginLoopTimes(kFrameSamples);
  DspLoadIncrement(DSP_AC1M, DSP_AR3);
  DspArithmeticShiftRight16(DSP_ACC1, DspWithStore(DSP_AR0, DSP_AC0M));
  DspStoreIncrement(DSP_AR0, DSP_AC0M);
  DspStoreIncrement(DSP_AR1, DSP_AC1M);
  DspNegate(DSP_ACC1, DspWithStore(DSP_AR1, DSP_AC1L));
  DspStoreIncrement(DSP_AR2, DSP_AC1M);
  DspStoreIncrement(DSP_AR2, DSP_AC1L);
  DspEndLoop();

  DspUse16Bits();
  addressHigh = historyHigh;
  addressLow = historyLow;
  SET_MAIN_MEMORY(addressHigh, addressLow);
  START_DMA(DSP_FROM_DATA, ADDRESS_OF(surround.history), kSize);
  WaitForDma();
  list = keptList;
  GO_TO NextCommand();
}

#endif

/* Stores bus B with one more channel after it, and adds a mono channel that the CPU made of the
 * last one: to the left side, and subtracted from the right one. Starts to work after the first
 * cache line.
 *
 * Parameters: where the bus goes, and the address of what comes back. */
void AddAuxBLeftAndRight(void) {
  enum {
    kFirstSize = kCacheLine,
    kChannels = 2,
    kStoredSize = kChannels * sizeof(Channel),
  };
  uint16_t firstSize DSP_REG("AC1.L");
  uint16_t keptList DSP_REG("IX0");
  uint16_t list DSP_REG("AR0");
  uint16_t added DSP_REG("AR0");
  uint16_t from DSP_REG("AR3");
  uint16_t to DSP_REG("AR2");
  uint16_t restHigh DSP_REG("AC0.M");
  uint16_t restLow DSP_REG("AC0.L");

  DspUse16Bits();
  READ_ADDRESS();
  START_DMA(DSP_FROM_DATA, ADDRESS_OF(auxB), kStoredSize);
  WaitForDma();

  READ_ADDRESS();
  gDmaDspAddress = ADDRESS_OF(auxB);
  gDmaControl = DSP_TO_DATA;
  DspClear(DSP_ACC1);
  DspLoadShortConstant(DSP_AC1L, kFirstSize);
  gDmaLength = firstSize;
  DspAddOther(DSP_ACC0);
  keptList = list;
  added = ADDRESS_OF(auxB);
  from = ADDRESS_OF(main.left);
  to = from;
  DspLoadShortConstant(DSP_AX0H, 0);
  WAIT_WHILE(gDmaControl, DSP_BUSY, 1);
  SET_MAIN_MEMORY(restHigh, restLow);
  START_DMA(DSP_TO_DATA, ADDRESS_OF(auxB) + kFirstSize / 2, kStoredSize - kFirstSize);

  DspUse40Bits();
  AddChannels(DSP_AR0);
  SubtractChannels(DSP_AR0);

  list = keptList;
  GO_TO NextCommand();
}

#if MUSY_VERSION >= MUSY_VERSION_CHECK(2, 0, 1)

/* The channel at $AR1 to the one at $AR2 and $AR3. */
SUBROUTINE AddMono(void) {
  DspUse40Bits();
  AddChannels(DSP_AR1);
  DspUse16Bits();
}

/* Loads a channel that the CPU made, and adds it. The address is in the list. */
STEP AddFromCpu(uint16_t channel) {
  uint16_t added DSP_REG("AR1");
  uint16_t to DSP_REG("AR2");
  uint16_t from DSP_REG("AR3");

  READ_ADDRESS();
  START_DMA(DSP_TO_DATA, ADDRESS_OF(scratch), sizeof(Channel));
  added = ADDRESS_OF(scratch);
  to = channel;
  from = channel;
  WaitForDma();
  AddMono();
}

/* Stores what the CPU changes for the next frame, and adds what it made of the last one, for the
 * four speakers of Dolby Pro Logic II: left and right, and those behind them in bus B.
 *
 * Parameters: where bus A and the left side of B go, where the surround side of B goes, and the
 * addresses of the four channels. */
void SendAuxAndMix(void) {
  DspUse16Bits();
  READ_ADDRESS();
  START_DMA(DSP_FROM_DATA, ADDRESS_OF(auxA), SIZE_OF(auxA));
  WaitForDma();
  READ_ADDRESS();
  START_DMA(DSP_FROM_DATA, ADDRESS_OF(auxB.surround), SIZE_OF(auxB.surround));
  WaitForDma();

  AddFromCpu(ADDRESS_OF(main.left));
  AddFromCpu(ADDRESS_OF(main.right));
  AddFromCpu(ADDRESS_OF(auxB.left));
  AddFromCpu(ADDRESS_OF(auxB.right));
  GO_TO NextCommand();
}

#endif
