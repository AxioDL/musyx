#include "Musyx.h"

TABLE Function kCommands[] = {
    [kCommandSetUpStudio] = SetUpStudio,
    [kCommandAddStudio] = AddStudio,
    [kCommandLoadVoice] = LoadVoice,
    [kCommandProcessVoices] = ProcessVoices,
    [kCommandMixAuxA] = MixAuxA,
    [kCommandMixAuxB] = MixAuxB,
    [kCommandStoreMain] = StoreMain,
    [kCommandSetLeftAndRight] = SetLeftAndRight,
    [kCommandEncodeSurround] = EncodeSurround,
    [kCommandAddAuxB] = AddAuxB,
    [kCommandIgnore0a] = Ignore0a,
    [kCommandIgnore0b] = Ignore0b,
    [kCommandIgnore0c] = Ignore0c,
    [kCommandReadMoreCommands] = ReadMoreCommands,
    [kCommandOutput] = Output,
    [kCommandEndCommands] = EndCommands,
    [kCommandAddAuxBLeftAndRight] = AddAuxBLeftAndRight,
    [kCommandSetOppositeLeftAndRight] = SetOppositeLeftAndRight,
#if MUSY_VERSION >= MUSY_VERSION_CHECK(2, 0, 1)
    [kCommandCompress] = Compress,
    [kCommandSendAuxAndMix] = SendAuxAndMix,
#endif
};

#if MUSY_VERSION >= MUSY_VERSION_CHECK(2, 0, 1)

/* Index = mixer & 0xf. By bits 0 to 3 of a voice's mixer: 1 left, 2 right, 4 surround, 8 ramps. */
TABLE Function kMixers[] = {
    MixNothing,
    MixLeft,
    MixRight,
    MixBoth,
    MixSurround,
    MixLeftAndSurround,
    MixRightAndSurround,
    MixBothAndSurround,
    MixNothing,
    RampLeft,
    RampRight,
    RampBoth,
    RampSurround,
    RampLeftAndSurround,
    RampRightAndSurround,
    RampBothAndSurround,
};

/* Index = (mixer >> 4) & 0x1f. By bits 4 to 8: 1 left, 2 right, 4 ramps for them, 8 surround, 16 a
 * ramp for that. */
TABLE Function kAuxAMixers[] = {
    MixNothing,
    MixAuxALeft,
    MixAuxARight,
    MixAuxABoth,
    MixNothing,
    RampAuxALeft,
    RampAuxARight,
    RampAuxABoth,
    MixAuxASurround,
    MixAuxASurroundThenMixLeft,
    MixAuxASurroundThenMixRight,
    MixAuxASurroundThenMixBoth,
    MixAuxASurround,
    MixAuxASurroundThenRampLeft,
    MixAuxASurroundThenRampRight,
    MixAuxASurroundThenRampBoth,
    MixNothing,
    MixAuxALeft,
    MixAuxARight,
    MixAuxABoth,
    MixNothing,
    RampAuxALeft,
    RampAuxARight,
    RampAuxABoth,
    RampAuxASurround,
    RampAuxASurroundThenMixLeft,
    RampAuxASurroundThenMixRight,
    RampAuxASurroundThenMixBoth,
    RampAuxASurround,
    RampAuxASurroundThenRampLeft,
    RampAuxASurroundThenRampRight,
    RampAuxASurroundThenRampBoth,
};

/* Index = mixer >> 9. By bits 9 to 14: the same, and 32 for the speakers behind the listener. */
TABLE Function kAuxBMixers[] = {
    MixNothing,
    MixAuxBLeft,
    MixAuxBRight,
    MixAuxBBoth,
    MixNothing,
    RampAuxBLeft,
    RampAuxBRight,
    RampAuxBBoth,
    MixAuxBSurround,
    MixAuxBSurroundThenMixLeft,
    MixAuxBSurroundThenMixRight,
    MixAuxBSurroundThenMixBoth,
    MixAuxBSurround,
    MixAuxBSurroundThenRampLeft,
    MixAuxBSurroundThenRampRight,
    MixAuxBSurroundThenRampBoth,
    MixNothing,
    MixAuxBLeft,
    MixAuxBRight,
    MixAuxBBoth,
    MixNothing,
    RampAuxBLeft,
    RampAuxBRight,
    RampAuxBBoth,
    RampAuxBSurround,
    RampAuxBSurroundThenMixLeft,
    RampAuxBSurroundThenMixRight,
    RampAuxBSurroundThenMixBoth,
    RampAuxBSurround,
    RampAuxBSurroundThenRampLeft,
    RampAuxBSurroundThenRampRight,
    RampAuxBSurroundThenRampBoth,
    MixNothing,
    MixAuxBLeftCenter,
    MixAuxBRightCenter,
    MixAuxBBothCenter,
    MixNothing,
    RampAuxBLeftCenter,
    RampAuxBRightCenter,
    RampAuxBBothCenter,
    MixAuxBSurround,
    MixAuxBSurroundThenMixLeftCenter,
    MixAuxBSurroundThenMixRightCenter,
    MixAuxBSurroundThenMixBothCenter,
    MixAuxBSurround,
    MixAuxBSurroundThenRampLeftCenter,
    MixAuxBSurroundThenRampRightCenter,
    MixAuxBSurroundThenRampBothCenter,
    MixNothing,
    MixAuxBLeftCenter,
    MixAuxBRightCenter,
    MixAuxBBothCenter,
    MixNothing,
    RampAuxBLeftCenter,
    RampAuxBRightCenter,
    RampAuxBBothCenter,
    RampAuxBSurround,
    RampAuxBSurroundThenMixLeftCenter,
    RampAuxBSurroundThenMixRightCenter,
    RampAuxBSurroundThenMixBothCenter,
    RampAuxBSurround,
    RampAuxBSurroundThenRampLeftCenter,
    RampAuxBSurroundThenRampRightCenter,
    RampAuxBSurroundThenRampBothCenter,
};

#else

/* Index = mixer. By a voice's mixer: 1 bus A, 2 bus B, 4 surround, 8 ramps, 16 for Dolby Pro Logic
 * II, which only knows bus A besides. */
TABLE Function kMixers[] = {
    MixMain,          MixMainA,       MixMainB,        MixMainAB,     MixSurround,
    MixSurroundA,     MixSurroundB,   MixSurroundAB,   RampMain,      RampMainA,
    RampMainB,        RampMainAB,     RampSurround,    RampSurroundA, RampSurroundB,
    RampSurroundAB,   MixMainCenterB, MixMainCenterBA, MixMain,       MixMain,
    MixMain,          MixMain,        MixMain,         MixMain,       RampMainCenterB,
    RampMainCenterBA, MixMain,        MixMain,         MixMain,       MixMain,
    MixMain,          MixMain,
};

#endif

TABLE Function kSources[] = {ResampleWithFilter, ResampleLinearly, CopySamples};

/* The filters for ResampleWithFilter, one after the other in the coefficient ROM. Each has 4 taps
 * for each of 128 positions between two samples, 512 words: 0x1000, 0x1200, 0x1400.
 * The coefficients for a sample start at filter + position * 4.
 *
 * They are samples of a low-pass, sinc(cutoff * x) * window(x), where sinc(x) is
 * sin(pi * x) / (pi * x). With t = i - 255.5 for i = 0 to 511, x is t / 128, and a sample at tap k
 * of position p is number i = (3 - k) * 128 + p. The peak makes the sum of all about
 * 128 * 32768:
 *   0: cutoff 0.5, Hamming window 0.54 + 0.46 * cos(pi * t / 255.5), peak 19426 (exact)
 *   1: cutoff 0.7529, Kaiser window I0(7 * sqrt(1 - (t / 255)^2)) / I0(7), peak 26287
 *      (within 1)
 *   2: cutoff 1, Hamming window, peak 32640 (exact) */
#define FILTER(number) (DSP_COEFFICIENT_ROM + (number) * kTaps * kPositions)
TABLE uint16_t kFilters[] = {FILTER(0), FILTER(1), FILTER(2)};
