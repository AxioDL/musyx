/* The DSP program of MusyX, which mixes the sound of a game. salBuildCommandList in
 * runtime/hw_dspctrl.c gives it its commands. Compiles to exactly the original programs with
 * gc-audiator (https://github.com/PrimeDecomp/gc-audiator).
 *
 *   1.5.0 to 2.0.0  one program
 *   2.0.1           the compressor, the low-pass filter for voices, separate mixers for every bus
 *   2.0.3           the same, but counts the loops of all streams, not only ADPCM
 *   2.0.4           better linear resampling (from the prototype of Metroid Prime 3)
 *   2.0.5           without voices that are not resampled, and without surround encoding (from
 *                   Metroid Prime Trilogy)
 *
 * There are no libraries of the last two, so their numbers are not official. The runtime so far
 * calls Trilogy 2.0.4.
 *
 * Sources:
 *
 *   musyx/dspvoice.h, runtime/hw_dspctrl.c and runtime/dsp_import.c
 *     The structures it shares with the CPU, and the program of 2.0.1.
 *
 *   https://github.com/dolphin-emu/dolphin
 *     The names of the commands, which are those of an early AX, and what they do
 *     (Source/Core/Core/HW/DSPHLE/UCodes/AX.h). */

#pragma once

#include "Protocol.h"

#include <dsp.h>
#include <musyx/version.h>
#include <stddef.h>

/* The original programs have bugs, which are marked with BUG. With this they are fixed, and the
 * programs are not the original ones anymore. */
#ifndef MUSY_FIX_DSP_BUGS
#define MUSY_FIX_DSP_BUGS 0
#endif

/* Time is in frames of 5 ms at 32 kHz, and in blocks of 1 ms. */
enum {
  kBlockBits = 5,
  kBlockSamples = 1 << kBlockBits,
  kBlocks = 5,
  kFrameSamples = kBlocks * kBlockSamples,
};

/* The CPU's caches work with this many bytes, and what it shares is aligned to that. */
enum { kCacheLine = 32 };

/* Every result of the resampler can be made of four samples. */
enum {
  kTapBits = 2,
  kTaps = 1 << kTapBits,

  /* Between two samples, each with its own factors. */
  kPositionBits = 7,
  kPositions = 1 << kPositionBits,
};

/* A sum of samples has 32 bits, high half first. */
typedef uint16_t Sum[2];
typedef Sum Channel[kFrameSamples];

typedef struct {
  Channel left;
  Channel right;
  Channel surround;
} Bus;

/* A volume, and what is added to it after every sample. */
typedef struct {
  uint16_t volume;
  uint16_t delta;
} Ramp;

/* _PB: a voice, as the CPU has it in main memory. */
typedef struct {
  uint16_t next[2]; /* the address of the next voice, or 0 */
  uint16_t current[2];
  uint16_t source;       /* 0: any filter, 1: linear, 2: not resampled */
  uint16_t coefficients; /* for 0: one of three filters */
  uint16_t mixer;        /* which buses, see Tables.c */
  uint16_t state;
  uint16_t loopType; /* 1 for streams */

  struct {
    Ramp left;
    Ramp right;
    Ramp auxALeft;
    Ramp auxARight;
    Ramp auxBLeft;
    Ramp auxBRight;
    Ramp auxBSurround;
    Ramp surround;
    Ramp auxASurround;
  } mix;

  /* Delays one ear by up to a block. */
  struct {
    uint16_t isOn;
    uint16_t buffer[2]; /* the last block, in main memory */
    uint16_t left;
    uint16_t right;
    uint16_t targetLeft;
    uint16_t targetRight;
  } delay;

  /* Changes to this structure: how many before every block, and where they are. */
  struct {
    uint16_t counts[kBlocks];
    uint16_t data[2];
  } updates;

  /* The last sample on every channel, which the CPU fades out when a voice stops. */
  struct {
    uint16_t left;
    uint16_t auxALeft;
    uint16_t auxBLeft;
    uint16_t right;
    uint16_t auxARight;
    uint16_t auxBRight;
    uint16_t surround;
    uint16_t auxASurround;
    uint16_t auxBSurround;
  } last;

  Ramp envelope;
  uint16_t filter[3];
  uint16_t isLooped;

  /* For the accelerator, in the order of its ports. */
  struct {
    uint16_t format;
    uint16_t start[2];
    uint16_t end[2];
    uint16_t current[2];
    uint16_t coefficients[DSP_COEFFICIENT_COUNT];
    uint16_t gain;
    uint16_t predictorScale;
    uint16_t lastSample;
    uint16_t sampleBefore;
  } accelerator;

  struct {
    uint16_t ratio[2];
    uint16_t fraction;
    uint16_t samples[kTaps]; /* the last ones, for the next block */
  } resampler;

  struct {
    uint16_t predictorScale;
    uint16_t lastSample;
    uint16_t sampleBefore;
  } loop;

#if MUSY_VERSION >= MUSY_VERSION_CHECK(2, 0, 1)
  struct {
    uint16_t isOn;
    uint16_t last;
    uint16_t input;    /* the two factors: of a new sample, */
    uint16_t feedback; /* and of the last result */
  } lowPass;
#endif
  uint16_t loopCount; /* of a stream */
#if MUSY_VERSION < MUSY_VERSION_CHECK(2, 0, 1)
  uint16_t padding[2];
#endif
} Voice;

/* Where a block goes on every channel. */
typedef struct {
  uint16_t left;
  uint16_t right;
  uint16_t surround;
  uint16_t auxALeft;
  uint16_t auxARight;
  uint16_t auxASurround;
  uint16_t auxBLeft;
  uint16_t auxBRight;
  uint16_t auxBSurround;
} Targets;

enum {
  kUpdateWords = 0x40,
  kCommandWords = 0xc0,
  kVoiceWords = 0x80,
  kStepWords = kTaps * (kBlockSamples + 1),
  kSurroundTaps = 0x80, /* of the filter for the surround channel */
  kSurroundResultWords = 2 * kSurroundTaps,

  /* Between the known variables. */
  kUnknownWords1 = 3,
  kUnknownWords2 = 0x12,
  kUnknownWords3 = 0xe,
};

/* For the filter, at the end of the memory. The history is a circular buffer, so its address has to
 * be a multiple of its size. */
typedef struct {
  uint16_t history[kSurroundTaps];
  uint16_t result[kSurroundResultWords];
} SurroundWork;

/* Data memory from address 0. */
typedef union {
  struct {
    Bus main;
    uint16_t updates[kUpdateWords]; /* pairs of an index in the voice and a value */
    Bus auxA;
    Bus auxB;

    union {
      Voice voice;
      uint16_t voiceWords[kVoiceWords];
    };

    uint16_t commands[kCommandWords];

    /* The samples of a voice before they are mixed, after the last block of the frame before. */
    uint16_t before[kBlockSamples];
    uint16_t samples[kFrameSamples];

    /* What the resampler has to do for every sample. */
    uint16_t steps[kStepWords];

    struct {
      uint16_t blocksLeft;
      uint16_t nextUpdate;
      uint16_t nextCount;
      uint16_t command; /* where the list goes on */
      Targets targets;
      uint16_t unused1[kUnknownWords1];

      /* Functions and data for this voice. */
      uint16_t mix;
      uint16_t source;
      uint16_t filter;

      uint16_t saved[3];
      uint16_t unused2;
      uint16_t surroundPosition;
      uint16_t lastBlock;
      uint16_t input[2]; /* what AddStudio loads next */
      uint16_t unused3[kUnknownWords2];
      uint16_t alwaysZero;
      uint16_t unused4[kUnknownWords3];

      /* Where the samples for the channels are. */
      uint16_t left;
      uint16_t right;
      uint16_t block;
      uint16_t center;

#if MUSY_VERSION >= MUSY_VERSION_CHECK(2, 0, 1)
      uint16_t compressorStep;
      uint16_t compressorCommand;
      uint16_t mixAuxA;
      uint16_t mixAuxB;
#endif
    } state;

    uint16_t scratch[1]; /* for anything, up to the end of the memory */
  };

  struct {
    uint16_t beforeSurround[DSP_DATA_WORDS - sizeof(SurroundWork) / sizeof(uint16_t)];
    SurroundWork surround;
  };
} MusyxWork;

extern volatile MusyxWork gWork __attribute__((dsp_port(0)));

/* The address of a part of gWork, for address registers. */
#define ADDRESS_OF(member) (offsetof(MusyxWork, member) / sizeof(uint16_t))

/* Its size in bytes, for DMA. */
#define SIZE_OF(member) sizeof(((MusyxWork*)0)->member)

/* Steps that are functions here but part of their caller in the program. */
#define STEP static inline __attribute__((always_inline)) void

/* Functions of their own even where the compiler could put them into their caller. */
#define SUBROUTINE __attribute__((noinline)) void

/* Goes on with another function instead of returning. */
#define GO_TO __attribute__((musttail)) return

/* Functions that nothing uses, but which are in the program. */
#define UNUSED __attribute__((used, retain))

/* Tables in program memory. */
#define TABLE __attribute__((dsp_code)) const
typedef void (*Function)(void);

/* 2.0.1 has a nop after some loads. */
#if MUSY_VERSION == MUSY_VERSION_CHECK(2, 0, 1)
#define PAUSE() DspNop()
#else
#define PAUSE() (void)0
#endif

#define REPEAT_5(what) what what what what what
#define REPEAT_15(what) REPEAT_5(what) REPEAT_5(what) REPEAT_5(what)

/* Waits with a loop here, using the accumulator with this number. */
#define WAIT_WHILE(port, bits, accumulator)                                                        \
  do {                                                                                             \
    uint16_t value DSP_REG("AC" #accumulator ".M");                                                \
    do {                                                                                           \
      value = port;                                                                                \
      DspTestAllClear(DSP_ACC##accumulator, bits);                                                 \
    } while (DspIsNotLogicZero());                                                                 \
  } while (0)
#define WAIT_UNTIL(port, bits, accumulator)                                                        \
  do {                                                                                             \
    uint16_t value DSP_REG("AC" #accumulator ".M");                                                \
    do {                                                                                           \
      value = port;                                                                                \
      DspTestAllSet(DSP_ACC##accumulator, bits);                                                   \
    } while (DspIsNotLogicZero());                                                                 \
  } while (0)

#define WAIT_FOR_DMA() WAIT_WHILE(gDmaControl, DSP_BUSY, 0)
#define WAIT_FOR_CPU_TO_READ() WAIT_WHILE(gMailToCpuHigh, DSP_MAIL_WAITING, 0)
#define WAIT_FOR_CPU_MAIL() WAIT_UNTIL(gMailFromCpuHigh, DSP_MAIL_WAITING, 0)

/* Starts a transfer. The parameters are what each port gets. */
#define SET_MAIN_MEMORY(high, low)                                                                 \
  do {                                                                                             \
    gDmaMainMemoryHigh = high;                                                                     \
    gDmaMainMemoryLow = low;                                                                       \
  } while (0)
#define START_DMA(control, address, length)                                                        \
  do {                                                                                             \
    gDmaDspAddress = address;                                                                      \
    gDmaControl = control;                                                                         \
    gDmaLength = length;                                                                           \
  } while (0)

/* The next two words of the list of commands, which are an address in main memory. */
#define READ_ADDRESS()                                                                             \
  do {                                                                                             \
    uint16_t addressHigh DSP_REG("AC0.M");                                                         \
    uint16_t addressLow DSP_REG("AC0.L");                                                          \
    DspClear(DSP_ACC0);                                                                            \
    DspClear(DSP_ACC1, DspWithLoad(DSP_AC0M, DSP_AR0));                                            \
    DspLoadIncrement(DSP_AC0L, DSP_AR0);                                                           \
    SET_MAIN_MEMORY(addressHigh, addressLow);                                                      \
  } while (0)

/* The same, but with 16 bits from then on. */
#define READ_ADDRESS_16()                                                                          \
  do {                                                                                             \
    uint16_t addressHigh DSP_REG("AC0.M");                                                         \
    uint16_t addressLow DSP_REG("AC0.L");                                                          \
    DspClear(DSP_ACC0);                                                                            \
    DspClear(DSP_ACC1, DspWithLoad(DSP_AC0M, DSP_AR0));                                            \
    DspUse16Bits(DspWithLoad(DSP_AC0L, DSP_AR0));                                                  \
    SET_MAIN_MEMORY(addressHigh, addressLow);                                                      \
  } while (0)

/* Main.c */
SUBROUTINE Resume(void);
SUBROUTINE ReceiveCommands(void);
SUBROUTINE NextCommand(void); /* every command ends with this */

/* Commands, by their file. The list is at $AR0, after the number of the command. */
#if MUSY_VERSION >= MUSY_VERSION_CHECK(2, 0, 1)
SUBROUTINE Compress(void); /* Compressor.c */
#endif
SUBROUTINE SetUpStudio(void); /* Studio.c */
SUBROUTINE AddStudio(void);
SUBROUTINE AddAuxB(void);
SUBROUTINE StoreMain(void);
SUBROUTINE SetOppositeLeftAndRight(void);
SUBROUTINE ReadMoreCommands(void);
SUBROUTINE LoadVoice(void); /* Voice.c */
SUBROUTINE ProcessVoices(void);
SUBROUTINE MixAuxA(void); /* Buses.c */
SUBROUTINE MixAuxB(void);
SUBROUTINE Output(void);
SUBROUTINE Ignore0b(void);
SUBROUTINE Ignore0c(void);
SUBROUTINE Ignore0a(void);
SUBROUTINE EndCommands(void);
SUBROUTINE SetLeftAndRight(void);
SUBROUTINE EncodeSurround(void); /* Surround.c */
SUBROUTINE AddAuxBLeftAndRight(void);
#if MUSY_VERSION >= MUSY_VERSION_CHECK(2, 0, 1)
SUBROUTINE SendAuxAndMix(void);
#endif

/* Buses.c. Adds the bus at $IX2 to the main one, and stores or loads it. */
SUBROUTINE AddBus(void);
/* Adds a channel of another studio. */
SUBROUTINE AddChannel(void);
/* Changes $AC0.M. */
SUBROUTINE WaitForDma(void);

/* Sources.c. Decodes a block of samples to gWork.state.block. */
SUBROUTINE ResampleWithFilter(void);
SUBROUTINE ResampleLinearly(void);
SUBROUTINE CopySamples(void);

/* Mixers.c */
#if MUSY_VERSION >= MUSY_VERSION_CHECK(2, 0, 1)
SUBROUTINE MixNothing(void);
SUBROUTINE MixLeft(void);
SUBROUTINE MixRight(void);
SUBROUTINE MixBoth(void);
SUBROUTINE MixSurround(void);
SUBROUTINE MixLeftAndSurround(void);
SUBROUTINE MixRightAndSurround(void);
SUBROUTINE MixBothAndSurround(void);
SUBROUTINE RampLeft(void);
SUBROUTINE RampRight(void);
SUBROUTINE RampBoth(void);
SUBROUTINE RampSurround(void);
SUBROUTINE RampLeftAndSurround(void);
SUBROUTINE RampRightAndSurround(void);
SUBROUTINE RampBothAndSurround(void);
SUBROUTINE MixAuxALeft(void);
SUBROUTINE MixAuxARight(void);
SUBROUTINE MixAuxABoth(void);
SUBROUTINE RampAuxALeft(void);
SUBROUTINE RampAuxARight(void);
SUBROUTINE RampAuxABoth(void);
SUBROUTINE MixAuxASurround(void);
SUBROUTINE MixAuxASurroundThenMixLeft(void);
SUBROUTINE MixAuxASurroundThenMixRight(void);
SUBROUTINE MixAuxASurroundThenMixBoth(void);
SUBROUTINE MixAuxASurroundThenRampLeft(void);
SUBROUTINE MixAuxASurroundThenRampRight(void);
SUBROUTINE MixAuxASurroundThenRampBoth(void);
SUBROUTINE RampAuxASurround(void);
SUBROUTINE RampAuxASurroundThenMixLeft(void);
SUBROUTINE RampAuxASurroundThenMixRight(void);
SUBROUTINE RampAuxASurroundThenMixBoth(void);
SUBROUTINE RampAuxASurroundThenRampLeft(void);
SUBROUTINE RampAuxASurroundThenRampRight(void);
SUBROUTINE RampAuxASurroundThenRampBoth(void);
SUBROUTINE MixAuxBLeft(void);
SUBROUTINE MixAuxBRight(void);
SUBROUTINE MixAuxBBoth(void);
SUBROUTINE RampAuxBLeft(void);
SUBROUTINE RampAuxBRight(void);
SUBROUTINE RampAuxBBoth(void);
SUBROUTINE MixAuxBSurround(void);
SUBROUTINE MixAuxBSurroundThenMixLeft(void);
SUBROUTINE MixAuxBSurroundThenMixRight(void);
SUBROUTINE MixAuxBSurroundThenMixBoth(void);
SUBROUTINE MixAuxBSurroundThenRampLeft(void);
SUBROUTINE MixAuxBSurroundThenRampRight(void);
SUBROUTINE MixAuxBSurroundThenRampBoth(void);
SUBROUTINE RampAuxBSurround(void);
SUBROUTINE RampAuxBSurroundThenMixLeft(void);
SUBROUTINE RampAuxBSurroundThenMixRight(void);
SUBROUTINE RampAuxBSurroundThenMixBoth(void);
SUBROUTINE RampAuxBSurroundThenRampLeft(void);
SUBROUTINE RampAuxBSurroundThenRampRight(void);
SUBROUTINE RampAuxBSurroundThenRampBoth(void);
SUBROUTINE MixAuxBLeftCenter(void);
SUBROUTINE MixAuxBRightCenter(void);
SUBROUTINE MixAuxBBothCenter(void);
SUBROUTINE RampAuxBLeftCenter(void);
SUBROUTINE RampAuxBRightCenter(void);
SUBROUTINE RampAuxBBothCenter(void);
SUBROUTINE MixAuxBSurroundThenMixLeftCenter(void);
SUBROUTINE MixAuxBSurroundThenMixRightCenter(void);
SUBROUTINE MixAuxBSurroundThenMixBothCenter(void);
SUBROUTINE MixAuxBSurroundThenRampLeftCenter(void);
SUBROUTINE MixAuxBSurroundThenRampRightCenter(void);
SUBROUTINE MixAuxBSurroundThenRampBothCenter(void);
SUBROUTINE RampAuxBSurroundThenMixLeftCenter(void);
SUBROUTINE RampAuxBSurroundThenMixRightCenter(void);
SUBROUTINE RampAuxBSurroundThenMixBothCenter(void);
SUBROUTINE RampAuxBSurroundThenRampLeftCenter(void);
SUBROUTINE RampAuxBSurroundThenRampRightCenter(void);
SUBROUTINE RampAuxBSurroundThenRampBothCenter(void);
#else
SUBROUTINE MixMain(void);
SUBROUTINE MixMainA(void);
SUBROUTINE MixMainB(void);
SUBROUTINE MixMainAB(void);
SUBROUTINE MixSurround(void);
SUBROUTINE MixSurroundA(void);
SUBROUTINE MixSurroundB(void);
SUBROUTINE MixSurroundAB(void);
SUBROUTINE RampMain(void);
SUBROUTINE RampMainA(void);
SUBROUTINE RampMainB(void);
SUBROUTINE RampMainAB(void);
SUBROUTINE RampSurround(void);
SUBROUTINE RampSurroundA(void);
SUBROUTINE RampSurroundB(void);
SUBROUTINE RampSurroundAB(void);
SUBROUTINE MixMainCenterB(void);
SUBROUTINE MixMainCenterBA(void);
SUBROUTINE RampMainCenterB(void);
SUBROUTINE RampMainCenterBA(void);
#endif

/* Tables.c. The numbers of the commands. */
enum {
  kCommandSetUpStudio,
  kCommandAddStudio,
  kCommandLoadVoice,
  kCommandProcessVoices,
  kCommandMixAuxA,
  kCommandMixAuxB,
  kCommandStoreMain,
  kCommandSetLeftAndRight,
  kCommandEncodeSurround,
  kCommandAddAuxB,
  kCommandIgnore0a,
  kCommandIgnore0b,
  kCommandIgnore0c,
  kCommandReadMoreCommands,
  kCommandOutput,
  kCommandEndCommands,
  kCommandAddAuxBLeftAndRight,
  kCommandSetOppositeLeftAndRight,
#if MUSY_VERSION >= MUSY_VERSION_CHECK(2, 0, 1)
  kCommandCompress,
  kCommandSendAuxAndMix,
#endif
  kCommandCount,
};
extern TABLE Function kCommands[];
extern TABLE Function kMixers[];
#if MUSY_VERSION >= MUSY_VERSION_CHECK(2, 0, 1)
extern TABLE Function kAuxAMixers[];
extern TABLE Function kAuxBMixers[];
#endif
extern TABLE Function kSources[];
extern TABLE uint16_t kFilters[];

/* Interrupts.c */
SUBROUTINE OnStackOverflow(void);
SUBROUTINE OnInterrupt2(void);
SUBROUTINE OnReadEnd(void);
SUBROUTINE OnWriteEnd(void);
SUBROUTINE OnSampleEnd(void);
SUBROUTINE OnInterrupt6(void);
SUBROUTINE OnCpuMail(void);

/* NextProgram.c */
SUBROUTINE Yield(void);
