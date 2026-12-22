#include "Musyx.h"

/* For this file, so that what calls them ends there. */
void Resume(void) __attribute__((noreturn));
void ReceiveCommands(void) __attribute__((noreturn));

static SUBROUTINE ResumeProgram(void) __attribute__((noreturn));
static SUBROUTINE StartNextProgram(void) __attribute__((noreturn));
static SUBROUTINE ResetDsp(void) __attribute__((noreturn));
static SUBROUTINE ReceiveMoreCommands(void) __attribute__((noreturn));

/* Wait for a mail, with its high half in the accumulator. */
static SUBROUTINE WaitForMail0(void);
static SUBROUTINE WaitForMail1(void);

/* What the CPU can say after the end of a list, by the low half of its mail. */
static TABLE Function kAnswers[] = {ResumeProgram, StartNextProgram, ResetDsp, ReceiveMoreCommands};

void Yield(void) {
  uint16_t answer DSP_REG("AC1.M");
  uint16_t function DSP_REG("AC1.M");
  uint16_t address DSP_REG("AC0.M");
  uint16_t entry DSP_REG("AR3");
  uint16_t target DSP_REG("AR3");

  DspUse16Bits();
  DspClear(DSP_ACC0);
  DspClear(DSP_ACC1);
  WaitForMail0();
  answer = gMailFromCpuLow;
  DspLoadAddress(DSP_AC0M, kAnswers);
  DspAddOther(DSP_ACC0);
  entry = address;
  DspLoadProgram(DSP_ACC1, DSP_AR3);
  target = function;
  DspJumpTo(DSP_AR3);
  DspHalt();
}

static void ResumeProgram(void) { Resume(); }

/* Gives the DSP to another program, after storing this one's data. */
static void StartNextProgram(void) {
  uint16_t saveHigh DSP_REG("AC0.M");
  uint16_t mailHigh DSP_REG("AC0.M");
  uint16_t word DSP_REG("AC0.M");
  uint16_t saveLow DSP_REG("AC0.L");
  uint16_t mailLow DSP_REG("AC0.L");
  uint16_t saveSize DSP_REG("AC1.L");
  uint16_t size DSP_REG("AC1.L");
  uint16_t saveFrom DSP_REG("AC1.M");
  uint16_t address DSP_REG("AC1.M");
  uint16_t otherMailHigh DSP_REG("AC1.M");

  /* Where the loader in the ROM expects everything. */
  uint16_t codeHigh DSP_REG("IX0");
  uint16_t codeLow DSP_REG("IX1");
  uint16_t codeAddress DSP_REG("IX2");
  uint16_t codeLength DSP_REG("IX3");
  uint16_t entry DSP_REG("AR0");
  uint16_t dataHigh DSP_REG("AX0.H");
  uint16_t dataLow DSP_REG("AX0.L");
  uint16_t dataLength DSP_REG("AX1.L");
  uint16_t dataAddress DSP_REG("AX1.H");

  DspClear(DSP_ACC0);
  DspClear(DSP_ACC1);
  WaitForMail0();
  saveLow = gMailFromCpuLow;
  WaitForMail1();
  saveSize = gMailFromCpuLow;
  WaitForMail1();
  saveFrom = gMailFromCpuLow;
  SET_MAIN_MEMORY(saveHigh, saveLow);
  gDmaControl = DSP_FROM_DATA;
  gDmaDspAddress = saveFrom;
  gDmaLength = saveSize;

  DspClear(DSP_ACC0);
  DspClear(DSP_ACC1);
  WaitForMail0();
  mailLow = gMailFromCpuLow;
  codeHigh = mailHigh;
  codeLow = mailLow;
  WaitForMail1();
  size = gMailFromCpuLow;
  WaitForMail1();
  address = gMailFromCpuLow;
  codeAddress = address;
  codeLength = size;
  DspClear(DSP_ACC0);
  WaitForMail0();
  word = gMailFromCpuLow;
  entry = word;

  DspClear(DSP_ACC1);
  WaitForMail1();
  dataLow = gMailFromCpuLow;
  dataHigh = otherMailHigh;
  WaitForMail0();
  dataLength = gMailFromCpuLow;
  WaitForMail0();
  dataAddress = gMailFromCpuLow;

  WAIT_FOR_DMA();
  DspRomStartProgram();
}

static void ResetDsp(void) { DspRomReset(); }

static void ReceiveMoreCommands(void) { ReceiveCommands(); }

static void WaitForMail0(void) { WAIT_FOR_CPU_MAIL(); }
static void WaitForMail1(void) { WAIT_UNTIL(gMailFromCpuHigh, DSP_MAIL_WAITING, 1); }
