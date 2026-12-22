/* What Nintendo's DSP programs have in common, for C and C++. */

#pragma once

/* Mails between the programs and the CPU's DSP library. */
enum {
  kMailFromDsp = 0xdcd1, /* high half */
  kReady = 0,            /* low halves */
  kResumed = 1,
  kYield = 2,
  kDone = 3,

  kMailFromCpu = 0xcdd1, /* high half */
  kNextProgram = 1,      /* low halves */
  kReset = 2,
};
