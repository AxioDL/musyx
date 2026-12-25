#include "Musyx.h"

#if MUSY_VERSION >= MUSY_VERSION_CHECK(2, 0, 1)

/* The table in main memory has curves of a frame each, with a factor for every sample: first those
 * that turn the sound down, one for every step already taken, then those that turn it up. */
enum {
  kCurveSize = kFrameSamples * sizeof(uint16_t),
  kCurvesDown = 11,
};

/* If the sample at $AR1 is louder than the threshold in ACC1, sets $AX0.L. */
#define CHECK_SAMPLE()                                                                             \
  do {                                                                                             \
    uint16_t foundLoud DSP_REG("AX0.L");                                                           \
    uint16_t yes DSP_REG("AX1.L");                                                                 \
    DspAbsolute(DSP_ACC0);                                                                         \
    DspCompare(DspWithLoad(DSP_AC0M, DSP_AR1));                                                    \
    DspOnlyIf(DSP_CARRY);                                                                          \
    foundLoud = yes;                                                                               \
    DspLoadIncrement(DSP_AC0L, DSP_AR1);                                                           \
  } while (0)

/* Loads the curve at ACC0. */
#define LOAD_CURVE()                                                                               \
  do {                                                                                             \
    uint16_t curveHigh DSP_REG("AC0.M");                                                           \
    uint16_t to DSP_REG("AC0.M");                                                                  \
    uint16_t control DSP_REG("AC0.M");                                                             \
    uint16_t size DSP_REG("AC0.M");                                                                \
    uint16_t curveLow DSP_REG("AC0.L");                                                            \
    SET_MAIN_MEMORY(curveHigh, curveLow);                                                          \
    to = ADDRESS_OF(scratch);                                                                      \
    gDmaDspAddress = to;                                                                           \
    DspLoadShortConstant(DSP_AC0M, DSP_TO_DATA);                                                   \
    gDmaControl = control;                                                                         \
    size = kCurveSize;                                                                             \
    gDmaLength = size;                                                                             \
  } while (0)

/* Multiplies a channel with the curve. */
STEP ApplyCurve(uint16_t channel) {
  uint16_t factors DSP_REG("AR3");
  uint16_t to DSP_REG("AR0");
  uint16_t from DSP_REG("AR1");

  factors = ADDRESS_OF(scratch);
  to = channel;
  from = channel;

  DspLoadIncrement(DSP_AX1L, DSP_AR3);
  DspLoadIncrement(DSP_AX0H, DSP_AR1);
  DspMultiplyRegisters(DSP_AX0H, DSP_AX1L, DspWithLoad(DSP_AX0L, DSP_AR1));
  DspMultiplyRegistersMoveLast(DSP_AX0L, DSP_AX1L, DSP_ACC0, DspWithLoad(DSP_AX1L, DSP_AR3));
  DspShiftLeft16(DSP_ACC0, DspWithLoad(DSP_AX0H, DSP_AR1));
  DspMultiplyRegistersAddLast(DSP_AX0H, DSP_AX1L, DSP_ACC0, DspWithLoad(DSP_AX0L, DSP_AR1));
  DspArithmeticShiftRight16(DSP_ACC0);

  DspBeginLoopTimes(kFrameSamples / 2);
  DspMultiplyRegistersMoveLast(DSP_AX0L, DSP_AX1L, DSP_ACC1, DspWithStoreLoad(DSP_ACC0, DSP_AX1L));
  DspShiftLeft16(DSP_ACC1, DspWithLoad(DSP_AX0H, DSP_AR1));
  DspMultiplyRegistersAddLast(DSP_AX0H, DSP_AX1L, DSP_ACC1, DspWithStore(DSP_AR0, DSP_AC0L));
  DspArithmeticShiftRight16(DSP_ACC1, DspWithLoad(DSP_AX0L, DSP_AR1));

  DspMultiplyRegistersMoveLast(DSP_AX0L, DSP_AX1L, DSP_ACC0, DspWithStoreLoad(DSP_ACC1, DSP_AX1L));
  DspShiftLeft16(DSP_ACC0, DspWithLoad(DSP_AX0H, DSP_AR1));
  DspMultiplyRegistersAddLast(DSP_AX0H, DSP_AX1L, DSP_ACC0, DspWithStore(DSP_AR0, DSP_AC1L));
  DspArithmeticShiftRight16(DSP_ACC0, DspWithLoad(DSP_AX0L, DSP_AR1));
  DspEndLoop();
}

/* Turns the main bus down while it is louder than a threshold.
 *
 * Parameters: the threshold, how many steps to stay down, and the address of the table. */
void Compress(void) {
  uint16_t foundLoud DSP_REG("AX0.L");
  uint16_t step DSP_REG("AX0.L");
  uint16_t offsetLow DSP_REG("AX0.L");
  uint16_t yes DSP_REG("AX1.L");
  uint16_t curveSize DSP_REG("AX1.L");
  uint16_t offsetHigh DSP_REG("AX0.H");
  uint16_t list DSP_REG("AR0");
  uint16_t samples DSP_REG("AR1");
  uint16_t wasFound DSP_REG("AC0.M");
  uint16_t stepsLeft DSP_REG("AC0.M");

  DspUnsignedLowHalves();
  DspUse40Bits();
  DspDoubleProducts();

  DspClear(DSP_ACC1);
  DspClear(DSP_ACC0, DspWithLoad(DSP_AC1L, DSP_AR0));
  foundLoud = false;
  yes = true;

  /* Left and right follow each other. */
  samples = ADDRESS_OF(main.left);
  PAUSE();
  DspLoadIncrement(DSP_AC0M, DSP_AR1);
  DspLoadIncrement(DSP_AC0L, DSP_AR1);
  DspBeginLoopTimes(kFrameSamples);
  CHECK_SAMPLE();
  CHECK_SAMPLE();
  DspEndLoop();

  wasFound = foundLoud;
  DspTest(DSP_ACC0);
  do {
    if (DspIsZero()) {
      stepsLeft = gWork.state.compressorStep;
      PAUSE();
      DspTest(DSP_ACC0);
      if (DspIsZero()) {
        /* Nothing to do. */
        DspLoadIncrement(DSP_AC0L, DSP_AR0);
        DspLoadIncrement(DSP_AC0L, DSP_AR0);
        DspLoadIncrement(DSP_AC0L, DSP_AR0);
        gWork.state.compressorCommand = list;
        break;
      }

      /* It was too loud before: one step less. */
      DspKeepProducts();
      DspDecrement(DSP_ACC0);
      gWork.state.compressorStep = stepsLeft;
      DspClearProduct();
      curveSize = kCurveSize;
      step = stepsLeft;
      DspMultiplyRegisters(DSP_AX0L, DSP_AX1L);
      DspLoadIncrement(DSP_AC0M, DSP_AR0);
      DspLoadIncrement(DSP_AC0M, DSP_AR0);
      DspLoadIncrement(DSP_AC0L, DSP_AR0);
      gWork.state.compressorCommand = list;

      offsetHigh = 0;
      offsetLow = kCurvesDown * kCurveSize;
      DspAddProduct(DSP_ACC0);
      DspAddPair(DSP_ACC0, DSP_AX0);
      LOAD_CURVE();
    } else {
      /* Too loud */
      DspKeepProducts();
      step = gWork.state.compressorStep;
      curveSize = kCurveSize;
      PAUSE();
      DspMultiplyRegisters(DSP_AX0L, DSP_AX1L);
      DspLoadIncrement(DSP_AC0M, DSP_AR0);
      PAUSE();
      gWork.state.compressorStep = stepsLeft;
      DspLoadIncrement(DSP_AC0M, DSP_AR0);
      DspLoadIncrement(DSP_AC0L, DSP_AR0);
      gWork.state.compressorCommand = list;
      DspAddProduct(DSP_ACC0);
      LOAD_CURVE();
    }

    WaitForDma();
    DspDoubleProducts(DspWithLoad(DSP_AX1L, DSP_AR0)); /* the load has no effect */
    ApplyCurve(ADDRESS_OF(main.left));
    ApplyCurve(ADDRESS_OF(main.right));
  } while (false);

  list = gWork.state.compressorCommand;
  GO_TO NextCommand();
}

#endif
