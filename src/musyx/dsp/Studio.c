#include "Musyx.h"

/* _SPB: for every channel a sum to start with, and what is added to it after every sample. */
typedef struct {
  Sum start;
  uint16_t delta;
} StudioChannel;

enum { kStudioChannels = 3 * sizeof(Bus) / sizeof(Channel) };

/* Fills the channel at $AR2 from the StudioChannel at $AR1. The first ones do not use parallel
 * loads. */
#define FILL_CHANNEL(test)                                                                         \
  do {                                                                                             \
    DspLoadIncrement(DSP_AC0M, DSP_AR1);                                                           \
    DspLoadIncrement(DSP_AC0L, DSP_AR1);                                                           \
    test;                                                                                          \
    if (DspIsZero()) {                                                                             \
      DspRepeatNext(DSP_AX0H);                                                                     \
      DspStoreIncrement(DSP_AR2, DSP_AC0M);                                                        \
    } else {                                                                                       \
      DspArithmeticShiftRight16(DSP_ACC1);                                                         \
      DspStoreIncrement(DSP_AR2, DSP_AC0M);                                                        \
      DspStoreIncrement(DSP_AR2, DSP_AC0L);                                                        \
      DspBeginLoop(DSP_AX1H);                                                                      \
      DspAddOther(DSP_ACC0);                                                                       \
      DspStoreIncrement(DSP_AR2, DSP_AC0M);                                                        \
      DspStoreIncrement(DSP_AR2, DSP_AC0L);                                                        \
      DspEndLoop();                                                                                \
    }                                                                                              \
  } while (0)

STEP FillMainChannel(void) {
  FILL_CHANNEL({
    DspTest(DSP_ACC0);
    DspLoadIncrement(DSP_AC1M, DSP_AR1);
  });
}

STEP FillAuxChannel(void) { FILL_CHANNEL(DspTest(DSP_ACC0, DspWithLoad(DSP_AC1M, DSP_AR1))); }

/* Starts all three buses.
 *
 * Parameters: the address of the StudioChannels. */
void SetUpStudio(void) {
  uint16_t addressHigh DSP_REG("AC0.M");
  uint16_t buffer DSP_REG("AC0.M");
  uint16_t control DSP_REG("AC0.M");
  uint16_t size DSP_REG("AC0.M");
  uint16_t addressLow DSP_REG("AC1.M");
  uint16_t from DSP_REG("AR1");
  uint16_t to DSP_REG("AR2");
  uint16_t steps DSP_REG("AX1.H");
  uint16_t channelWords DSP_REG("AX0.H");

  DspClear(DSP_ACC0);
  DspClear(DSP_ACC1, DspWithLoad(DSP_AC0M, DSP_AR0));
  DspUse16Bits(DspWithLoad(DSP_AC1M, DSP_AR0));
  SET_MAIN_MEMORY(addressHigh, addressLow);
  buffer = ADDRESS_OF(scratch);
  gDmaDspAddress = buffer;
  DspLoadShortConstant(DSP_AC0M, DSP_TO_DATA);
  gDmaControl = control;
  size = (kStudioChannels * sizeof(StudioChannel) + kCacheLine - 1) & ~(kCacheLine - 1);
  gDmaLength = size;

  from = ADDRESS_OF(scratch);
  to = ADDRESS_OF(main);
  steps = kFrameSamples - 1;
  channelWords = sizeof(Channel) / sizeof(uint16_t);
  DspClear(DSP_ACC0);
  DspClear(DSP_ACC1);
  DspUse40Bits();
  WaitForDma();

  FillMainChannel();
  FillMainChannel();
  FillMainChannel();

  to = ADDRESS_OF(auxA);
  FillAuxChannel();
  FillAuxChannel();
  FillAuxChannel();

  to = ADDRESS_OF(auxB);
  FillAuxChannel();
  FillAuxChannel();
  FillAuxChannel();

  GO_TO NextCommand();
}

/* Adds the output of another studio to all buses.
 *
 * Parameters: its address, and the volumes for main, A and B. */
void AddStudio(void) {
  uint16_t step DSP_REG("IX1");
  uint16_t addressHigh DSP_REG("AX0.H");
  uint16_t addressLow DSP_REG("AX0.L");
  uint16_t to DSP_REG("AR1");

  step = -1;
  DspClear(DSP_ACC0, DspWithLoad(DSP_AX0H, DSP_AR0));
  DspClear(DSP_ACC1, DspWithLoad(DSP_AX0L, DSP_AR0));
  DspUse16Bits(DspWithLoad(DSP_AX1L, DSP_AR0));
  gWork.state.saved[0] = addressHigh;
  gWork.state.saved[1] = addressLow;
  to = ADDRESS_OF(main);
  AddChannel();

  addressHigh = gWork.state.saved[0];
  addressLow = gWork.state.saved[1];
  DspClear(DSP_ACC1, DspWithLoad(DSP_AX1L, DSP_AR0));
  to = ADDRESS_OF(auxA);
  AddChannel();

  addressHigh = gWork.state.saved[0];
  addressLow = gWork.state.saved[1];
  DspClear(DSP_ACC1, DspWithLoad(DSP_AX1L, DSP_AR0));
  to = ADDRESS_OF(auxB);
  AddChannel();

  GO_TO NextCommand();
}

/* Adds what the CPU made of bus B to the main one.
 *
 * Parameters: its address. */
void AddAuxB(void) {
  uint16_t bus DSP_REG("IX2");

  bus = ADDRESS_OF(auxB);
  AddBus();
  GO_TO NextCommand();
}

/* Parameters: where the main bus goes. */
void StoreMain(void) {
  uint16_t toHigh DSP_REG("AC0.M");
  uint16_t toLow DSP_REG("AC0.L");

  DspClear(DSP_ACC0);
  DspUse16Bits();
  DspLoadIncrement(DSP_AC0M, DSP_AR0);
  DspLoadIncrement(DSP_AC0L, DSP_AR0);
  SET_MAIN_MEMORY(toHigh, toLow);
  START_DMA(DSP_FROM_DATA, ADDRESS_OF(main), SIZE_OF(main));
  WaitForDma();
  GO_TO NextCommand();
}

/* Loads a mono channel for the left side and its opposite for the right one, and clears the
 * surround channel. Starts to work after the first cache line.
 *
 * Parameters: its address. */
void SetOppositeLeftAndRight(void) {
  enum { kFirstSize = kCacheLine };
  uint16_t firstSize DSP_REG("AC1.L");
  uint16_t keptList DSP_REG("IX0");
  uint16_t list DSP_REG("AR0");
  uint16_t surround DSP_REG("AR0");
  uint16_t left DSP_REG("AR1");
  uint16_t right DSP_REG("AR2");
  uint16_t samples DSP_REG("AR3");
  uint16_t restHigh DSP_REG("AC0.M");
  uint16_t restLow DSP_REG("AC0.L");
  uint16_t count DSP_REG("AC1.M");

  READ_ADDRESS_16();
  gDmaDspAddress = ADDRESS_OF(scratch);
  gDmaControl = DSP_TO_DATA;
  DspClear(DSP_ACC1);
  DspLoadShortConstant(DSP_AC1L, kFirstSize);
  gDmaLength = firstSize;
  DspAddOther(DSP_ACC0);

  keptList = list;
  surround = ADDRESS_OF(main.surround);
  left = ADDRESS_OF(main.left);
  right = ADDRESS_OF(main.right);
  samples = ADDRESS_OF(scratch);
  DspLoadShortConstant(DSP_AX0H, 0);
  WAIT_WHILE(gDmaControl, DSP_BUSY, 1);
  SET_MAIN_MEMORY(restHigh, restLow);
  START_DMA(DSP_TO_DATA, ADDRESS_OF(scratch) + kFirstSize / 2, sizeof(Channel) - kFirstSize);

  count = kFrameSamples;
  DspUse40Bits();
  DspBeginLoop(DSP_AC1M);
  DspLoadIncrement(DSP_AC0M, DSP_AR3);
  DspStoreIncrement(DSP_AR0, DSP_AX0H);
  DspLoadIncrement(DSP_AC0L, DSP_AR3);
  DspStoreIncrement(DSP_AR0, DSP_AX0H);
  DspStoreIncrement(DSP_AR2, DSP_AC0M);
  DspNegate(DSP_ACC0, DspWithStore(DSP_AR2, DSP_AC0L));
  DspStoreIncrement(DSP_AR1, DSP_AC0M);
  DspStoreIncrement(DSP_AR1, DSP_AC0L);
  DspEndLoop();

  list = keptList;
  GO_TO NextCommand();
}

/* Goes on with another list.
 *
 * Parameters: its address and size. */
void ReadMoreCommands(void) {
  uint16_t addressHigh DSP_REG("AC0.M");
  uint16_t addressLow DSP_REG("AC0.L");
  uint16_t size DSP_REG("AC1.M");
  uint16_t list DSP_REG("AR0");

  /* BUG: the size becomes a multiple of 16, but the CPU gives multiples of 4, and only 3 are added.
   * So up to 12 bytes at the end of the list are not loaded, and what was there from the last list
   * runs instead. That mostly ends in a halt for an unknown command. Only the first list is safe,
   * as its size comes with a mail. The CPU starts another one after about 0xc0 words, which takes
   * many studios. */
  enum {
    kSizeUnit = 16,
#if MUSY_FIX_DSP_BUGS
    kSizeRounding = kSizeUnit - 1,
#else
    kSizeRounding = 3,
#endif
  };

  DspUse16Bits(DspWithLoad(DSP_AC0M, DSP_AR0));
  DspClear(DSP_ACC1, DspWithLoad(DSP_AC0L, DSP_AR0));
  DspLoadIncrement(DSP_AC1M, DSP_AR0);
  SET_MAIN_MEMORY(addressHigh, addressLow);
  gDmaDspAddress = ADDRESS_OF(commands);
  gDmaControl = DSP_TO_DATA;
  DspAddShortConstant(DSP_ACC1, kSizeRounding);
  DspAndConstant(DSP_ACC1, (uint16_t)~(kSizeUnit - 1));
  gDmaLength = size;
  WaitForDma();

  list = ADDRESS_OF(commands);
  GO_TO NextCommand();
}
