#include "Musyx.h"

/* Sums that are read at once with DspWithLoads from two channels, at $AR0 and $AR3, and written to
 * $AR2. The results of one sample are stored while the next one is computed. */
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

/* An even number of them. */
STEP AddSums(uint8_t count) {
  LOAD_SUMS(DSP_AR0);
  DspMovePair(DSP_ACC0, DSP_AX1);
  DspAddPair(DSP_ACC0, DSP_AX0);
  DspBeginLoopTimes(count / 2 - 1);
  LOAD_SUMS(DSP_AR0);
  ADD_SUMS(DSP_ACC1, DSP_AC0M, DSP_AC0L);
  LOAD_SUMS(DSP_AR0);
  ADD_SUMS(DSP_ACC0, DSP_AC1M, DSP_AC1L);
  DspEndLoop();
  LOAD_SUMS(DSP_AR0);
  ADD_SUMS(DSP_ACC1, DSP_AC0M, DSP_AC0L);
  DspStoreIncrement(DSP_AR2, DSP_AC1M);
  DspStoreIncrement(DSP_AR2, DSP_AC1L);
}

/* A bus that the CPU changes: stores it for the next frame, and adds what the CPU made of the last
 * one to the main bus.
 *
 * Parameters: where it goes, and the address of what comes back. */
STEP MixAux(uint16_t bus) {
  uint16_t busToAdd DSP_REG("IX2");
  uint16_t from DSP_REG("AC0.M");

  DspUse16Bits();
  busToAdd = bus;
  READ_ADDRESS();
  from = busToAdd;
  START_DMA(DSP_FROM_DATA, from, sizeof(Bus));
  WaitForDma();
  AddBus();
}

void MixAuxA(void) {
  MixAux(ADDRESS_OF(auxA));
  GO_TO NextCommand();
}

void MixAuxB(void) {
  MixAux(ADDRESS_OF(auxB));
  GO_TO NextCommand();
}

/* Stores the surround channel, and the other two as samples of 16 bits for the audio interface,
 * right before left.
 *
 * Parameters: where the surround channel goes, and where the samples go. */
void Output(void) {
  enum {
    kOutputPieces = 5,
    kOutputSamples = kFrameSamples / kOutputPieces,
    kOutputSize = kOutputSamples * 2 * sizeof(uint16_t), /* left and right */
  };
  uint16_t surroundHigh DSP_REG("AC0.M");
  uint16_t samplesHigh DSP_REG("AC0.M");
  uint16_t samplesLow DSP_REG("AC0.L");
  uint16_t surroundLow DSP_REG("AC1.M");
  uint16_t from DSP_REG("AC1.M");
  uint16_t control DSP_REG("AC1.M");
  uint16_t size DSP_REG("AC1.M");
  uint16_t nextHigh DSP_REG("AX0.H");
  uint16_t nextLow DSP_REG("AX0.L");
  uint16_t to DSP_REG("AR1");
  uint16_t right DSP_REG("AR2");
  uint16_t left DSP_REG("AR3");
  uint16_t piece DSP_REG("AX1.H");
  uint16_t pieceSize DSP_REG("AX1.L");

  DspSignedLowHalves();
  DspDoubleProducts();
  DspClear(DSP_ACC0);
  DspClear(DSP_ACC1, DspWithLoad(DSP_AC0M, DSP_AR0));
  DspLoadIncrement(DSP_AC1M, DSP_AR0);
  SET_MAIN_MEMORY(surroundHigh, surroundLow);
  START_DMA(DSP_FROM_DATA, ADDRESS_OF(main.surround), SIZE_OF(main.surround));

  DspUse40Bits(DspWithLoad(DSP_AX0H, DSP_AR0));
  DspClear(DSP_ACC0, DspWithLoad(DSP_AX0L, DSP_AR0));
  to = ADDRESS_OF(auxA);
  left = ADDRESS_OF(main.left);
  right = ADDRESS_OF(main.right);
  pieceSize = kOutputSize;
  WaitForDma();

  DspBeginLoopTimes(kOutputPieces);
  piece = to;

  /* 40-bit mode limits the samples to 16 bits when it stores them. */
  DspBeginLoopTimes(kOutputSamples);
  DspClear(DSP_ACC1, DspWithLoad(DSP_AC0M, DSP_AR2));
  DspLoadIncrement(DSP_AC0L, DSP_AR2);
  DspShiftLeft16(DSP_ACC0, DspWithLoad(DSP_AC1M, DSP_AR3));
  DspLoadIncrement(DSP_AC1L, DSP_AR3);
  DspShiftLeft16(DSP_ACC1, DspWithStore(DSP_AR1, DSP_AC0M));
  DspClear(DSP_ACC0, DspWithStore(DSP_AR1, DSP_AC1M));
  DspEndLoop();

  DspClear(DSP_ACC1);
  DspMovePair(DSP_ACC0, DSP_AX0);
  SET_MAIN_MEMORY(samplesHigh, samplesLow);
  from = piece;
  gDmaDspAddress = from;
  DspLoadShortConstant(DSP_AC1M, DSP_FROM_DATA);
  gDmaControl = control;
  size = pieceSize;
  gDmaLength = size;
  DspAddPairLow(DSP_ACC0, DSP_AX1L);
  nextHigh = samplesHigh;
  nextLow = samplesLow;
  DspClear(DSP_ACC0);
  DspEndLoop();

  WAIT_FOR_DMA();
  GO_TO NextCommand();
}

/* Commands without an effect here. */
void Ignore0b(void) { GO_TO NextCommand(); }
void Ignore0c(void) { GO_TO NextCommand(); }
void Ignore0a(void) { GO_TO NextCommand(); }

/* The end of the list. */
void EndCommands(void) {
  gMailToCpuHigh = kMailFromDsp;
  gMailToCpuLow = kYield;
  gInterruptCpu = 1;
  GO_TO Yield();
}

/* What was behind that once. */
UNUSED void AfterEndCommands(void) { GO_TO ReceiveCommands(); }

/* A bus is loaded in pieces of this size. */
enum {
  kPieces = 10,
  kPieceSamples = sizeof(Bus) / sizeof(Sum) / kPieces,
  kPieceSize = kPieceSamples * sizeof(Sum),
};

/* The bus is loaded in pieces, to two buffers one after the other. While one is loading, the other
 * is used. */
void AddBus(void) {
  uint16_t addressHigh DSP_REG("AC1.M");
  uint16_t addressLow DSP_REG("AC1.L");
  uint16_t to DSP_REG("AC1.L");
  uint16_t pieceHigh DSP_REG("AX0.H");
  uint16_t pieceLow DSP_REG("AX0.L");
  uint16_t bus DSP_REG("IX2");
  uint16_t keptList DSP_REG("IX1");
  uint16_t control DSP_REG("AC0.M");
  uint16_t size DSP_REG("AC0.L");
  uint16_t list DSP_REG("AR0");
  uint16_t from DSP_REG("AR0");
  uint16_t next DSP_REG("AR1");
  uint16_t pieceWords DSP_REG("AX1.L");
  uint16_t sums DSP_REG("AR3");
  uint16_t result DSP_REG("AR2");

  DspUse16Bits();
  DspLoadIncrement(DSP_AC1M, DSP_AR0);
  DspLoadIncrement(DSP_AC1L, DSP_AR0);
  pieceHigh = addressHigh;
  pieceLow = addressLow;
  SET_MAIN_MEMORY(addressHigh, addressLow);
  DspClear(DSP_ACC1);
  to = bus;
  gDmaDspAddress = to;
  DspLoadShortConstant(DSP_AC0M, DSP_TO_DATA);
  gDmaControl = control;
  DspClear(DSP_ACC0);
  size = kPieceSize;
  gDmaLength = size;

  /* Where the next piece is, and where it goes. */
  keptList = list;
  next = ADDRESS_OF(scratch);
  DspAddPair(DSP_ACC0, DSP_AX0);
  DspStoreIncrement(DSP_AR1, DSP_AC0M);
  DspStoreIncrement(DSP_AR1, DSP_AC0L);
  DspLoadShortConstant(DSP_AX1H, 0);
  pieceWords = kPieceSize / sizeof(uint16_t);
  DspAddPair(DSP_ACC1, DSP_AX1);
  DspStoreIncrement(DSP_AR1, DSP_AC1L);

  next = ADDRESS_OF(scratch);
  from = bus;
  sums = ADDRESS_OF(main);
  result = sums;
  WAIT_WHILE(gDmaControl, DSP_BUSY, 1);

  DspBeginLoopTimes(kPieces - 1);
  DspUse16Bits();
  DspLoadIncrement(DSP_AX0H, DSP_AR1);
  DspLoadIncrement(DSP_AX0L, DSP_AR1);
  DspMovePair(DSP_ACC1, DSP_AX0);
  SET_MAIN_MEMORY(addressHigh, addressLow);
  DspClear(DSP_ACC1);
  DspLoadIncrement(DSP_AC1L, DSP_AR1);
  gDmaDspAddress = to;
  gDmaControl = DSP_TO_DATA;
  DspClear(DSP_ACC0);
  size = kPieceSize;
  gDmaLength = size;

  next = ADDRESS_OF(scratch);
  DspAddPair(DSP_ACC0, DSP_AX0);
  DspStoreIncrement(DSP_AR1, DSP_AC0M);
  DspStoreIncrement(DSP_AR1, DSP_AC0L);
  DspLoadShortConstant(DSP_AX1H, 0);
  DspLoadShortConstant(DSP_AX1L, kPieceSize / sizeof(uint16_t));
  DspAddPair(DSP_ACC1, DSP_AX1);
  DspStoreIncrement(DSP_AR1, DSP_AC1L);
  next = ADDRESS_OF(scratch);

  DspUse40Bits();
  AddSums(kPieceSamples);
  DspEndLoop();

  AddSums(kPieceSamples);
  list = keptList;
}

/* Loads $AC1.L bytes from $AX0 to $AX1.H. */
SUBROUTINE StartInput(void);
/* Adds a piece at $AR3 to $AR1, with the volume $AX1.L. */
SUBROUTINE AddInput(void);

/* A bus of another studio to the one at $AR1, with the volume $AX1.L. The pieces go to two buffers
 * in turn. */
void AddChannel(void) {
  enum {
    kFirst = ADDRESS_OF(scratch),
    kSecond = kFirst + kPieceSize / sizeof(uint16_t),
  };
  uint16_t piece DSP_REG("AR3");

#define START_PIECE(buffer)                                                                        \
  do {                                                                                             \
    uint16_t to DSP_REG("AX1.H");                                                                  \
    uint16_t size DSP_REG("AC1.L");                                                                \
    to = buffer;                                                                                   \
    size = kPieceSize;                                                                             \
    StartInput();                                                                                  \
    DspAddPair(DSP_ACC1, DSP_AX0);                                                                 \
  } while (0)
#define KEEP_ADDRESS()                                                                             \
  do {                                                                                             \
    uint16_t high DSP_REG("AC1.M");                                                                \
    uint16_t low DSP_REG("AC1.L");                                                                 \
    gWork.state.input[0] = high;                                                                   \
    gWork.state.input[1] = low;                                                                    \
  } while (0)
#define LOAD_ADDRESS()                                                                             \
  do {                                                                                             \
    uint16_t high DSP_REG("AX0.H");                                                                \
    uint16_t low DSP_REG("AX0.L");                                                                 \
    high = gWork.state.input[0];                                                                   \
    low = gWork.state.input[1];                                                                    \
  } while (0)

  DspUse16Bits();
  START_PIECE(kFirst);
  KEEP_ADDRESS();
  DspClear(DSP_ACC1);
  WaitForDma();

  DspBeginLoopTimes((kPieces - 2) / 2);
  LOAD_ADDRESS();
  START_PIECE(kSecond);
  KEEP_ADDRESS();
  piece = kFirst;
  AddInput();

  DspClear(DSP_ACC1);
  LOAD_ADDRESS();
  START_PIECE(kFirst);
  KEEP_ADDRESS();
  piece = kSecond;
  AddInput();
  DspNop();
  DspNop();
  DspUse16Bits();
  DspClear(DSP_ACC1);
  DspEndLoop();

  LOAD_ADDRESS();
  START_PIECE(kSecond);
  piece = kFirst;
  AddInput();
  piece = kSecond;
  AddInput();
}

void StartInput(void) {
  uint16_t addressHigh DSP_REG("AX0.H");
  uint16_t addressLow DSP_REG("AX0.L");
  uint16_t to DSP_REG("AX1.H");
  uint16_t size DSP_REG("AC1.L");

  DspUse16Bits();
  SET_MAIN_MEMORY(addressHigh, addressLow);
  gDmaDspAddress = to;
  gDmaControl = DSP_TO_DATA;
  gDmaLength = size;
}

void AddInput(void) {
  DspUse40Bits();
  DspUnsignedLowHalves();
  DspDoubleProducts();
  DspLoadIncrement(DSP_AX0H, DSP_AR3);
  DspLoadIncrement(DSP_AX0L, DSP_AR3);
  DspMultiplyRegisters(DSP_AX0L, DSP_AX1L);
  DspMultiplyRegistersMoveLast(DSP_AX0H, DSP_AX1L, DSP_ACC0);
  DspBeginLoopTimes(kPieceSamples);
  DspArithmeticShiftRight16(DSP_ACC0, DspWithLoad(DSP_AC1M, DSP_AR1));
  DspAddProduct(DSP_ACC0, DspWithLoadStep(DSP_AC1L, DSP_AR1));
  DspLoadIncrement(DSP_AX0H, DSP_AR3);
  DspAddOther(DSP_ACC1, DspWithLoad(DSP_AX0L, DSP_AR3));
  DspMultiplyRegisters(DSP_AX0L, DSP_AX1L, DspWithStore(DSP_AR1, DSP_AC1M));
  DspMultiplyRegistersMoveLast(DSP_AX0H, DSP_AX1L, DSP_ACC0, DspWithStore(DSP_AR1, DSP_AC1L));
  DspEndLoop();
}

void WaitForDma(void) { WAIT_FOR_DMA(); }
UNUSED void WaitForCpuMail(void) { WAIT_FOR_CPU_MAIL(); }
UNUSED void WaitForCpuToRead(void) { WAIT_FOR_CPU_TO_READ(); }
UNUSED void WaitForCpuToReadAgain(void) { WAIT_FOR_CPU_TO_READ(); }

/* Loads a mono channel for both sides, and clears the surround channel. Starts to work after the
 * first cache line.
 *
 * Parameters: its address. */
void SetLeftAndRight(void) {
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
  DspStoreIncrement(DSP_AR2, DSP_AC0L);
  DspStoreIncrement(DSP_AR1, DSP_AC0M);
  DspStoreIncrement(DSP_AR1, DSP_AC0L);
  DspEndLoop();

  list = keptList;
  GO_TO NextCommand();
}
