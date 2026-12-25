#include "Musyx.h"

enum {
  kCommandsFollow = 0xbabe, /* high half of a mail with the length of the list */
  kAddressMask = 0x7fff,

  /* Mails for errors. */
  kReturnedHigh = 0xfbad, /* a command came back, which none does */
  kReturnedLow = 0x8080,
  kUnknownCommand = 0xbaad, /* high half, before the command */
};

/* BUG: 2.0.0 also accepts the command after the last one, which then is the first mixer. */
#if MUSY_VERSION >= MUSY_VERSION_CHECK(2, 0, 1) || MUSY_FIX_DSP_BUGS
enum { kLastCommand = kCommandCount - 1 };
#else
enum { kLastCommand = kCommandCount };
#endif

STEP SetUp(void) {
  DspSetStatusBit8();
  DspEnableInterrupts();
  DspClearStatusBit10();
  DspEnableCpuInterrupt();
  DspSetStatusBit12();

  DspUse16Bits();
  DspSignedLowHalves();
  DspKeepProducts();
  rShortAddressPage = DSP_HARDWARE_PAGE;
}

STEP Tell(uint16_t message) {
  gMailToCpuHigh = kMailFromDsp;
  gMailToCpuLow = message;
  gInterruptCpu = 1;
  WAIT_FOR_CPU_TO_READ();
}

__attribute__((dsp_entry)) void Start(void) {
  uint16_t history DSP_REG("AC0.M");
  uint16_t zero DSP_REG("AC0.M");

  SetUp();

  DspClear(DSP_ACC0);
  DspClear(DSP_ACC1);
  history = ADDRESS_OF(surround.history);
  gWork.state.surroundPosition = history;
  DspClear(DSP_ACC0);
  gWork.state.alwaysZero = zero;
  /* BUG: nothing sets this at first, and nothing clears data memory. If it is not 0, the compressor
   * uses what is behind its table for as many frames. */
#if MUSY_VERSION >= MUSY_VERSION_CHECK(2, 0, 1) && MUSY_FIX_DSP_BUGS
  gWork.state.compressorStep = zero;
#endif

  Tell(kReady);
  GO_TO ReceiveCommands();
}

/* After another program had the DSP. */
void Resume(void) {
  SetUp();
  Tell(kResumed);
  GO_TO ReceiveCommands();
}

/* Two mails: the length of the list, and its address. */
void ReceiveCommands(void) {
  uint16_t control DSP_REG("AC0.M");
  uint16_t size DSP_REG("AC1.M");
  uint16_t list DSP_REG("AR0");
  uint16_t expected DSP_REG("AC1.M");
  uint16_t length DSP_REG("AX1.H");

  DspUse16Bits();
  DspClear(DSP_ACC0);
  DspClear(DSP_ACC1);
  expected = kCommandsFollow;
  do {
    WAIT_FOR_CPU_MAIL();
    DspCompare();
  } while (DspIsNotZero());

  length = gMailFromCpuLow;

  uint16_t addressHigh DSP_REG("AC0.M");
  uint16_t addressLow DSP_REG("AC1.M");
  DspClear(DSP_ACC0);
  WAIT_FOR_CPU_MAIL();
  addressLow = gMailFromCpuLow;
  addressHigh = addressHigh & kAddressMask;
  SET_MAIN_MEMORY(addressHigh, addressLow);
  gDmaDspAddress = ADDRESS_OF(commands);
  DspClear(DSP_ACC0);
  gDmaControl = control; /* DSP_TO_DATA */
  size = length;
  gDmaLength = size;
  WaitForDma();

  list = ADDRESS_OF(commands);
  GO_TO NextCommand();
}

void NextCommand(void) {
  uint16_t address DSP_REG("AC0.M");
  uint16_t command DSP_REG("AC0.M");
  uint16_t function DSP_REG("AR3");

  DspUse16Bits();
  DspClear(DSP_ACC0);
  DspClear(DSP_ACC1, DspWithLoad(DSP_AC0M, DSP_AR0));
  DspTest(DSP_ACC0);
  if (!DspIsLess()) {
    DspLoadShortConstant(DSP_AX0H, kLastCommand);
    DspCompareRegister(DSP_ACC0, DSP_AX0H);
    if (!DspIsGreater()) {
      DspLoadAddress(DSP_AC1M, kCommands);
      DspAddOther(DSP_ACC0);
      function = command;
      DspLoadProgram(DSP_ACC0, DSP_AR3);
      function = address;
      DspJumpTo(DSP_AR3);

      gMailToCpuHigh = kReturnedHigh;
      gMailToCpuLow = kReturnedLow;
      DspHalt();
    }
  }

  /* An unknown command */
  gMailToCpuHigh = kUnknownCommand;
  gMailToCpuLow = command;
  DspHalt();
}
