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

/* By bits 0 to 3 of a voice's mixer: 1 left, 2 right, 4 surround, 8 ramps. */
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

/* By bits 4 to 8: 1 left, 2 right, 4 ramps for them, 8 surround, 16 a ramp for that. */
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

/* By bits 9 to 14: the same, and 32 for the speakers behind the listener. */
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

/* By a voice's mixer: 1 bus A, 2 bus B, 4 surround, 8 ramps, 16 for Dolby Pro Logic II, which only
 * knows bus A besides. */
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

/* The filters for ResampleWithFilter, one after the other in the coefficient ROM. */
#define FILTER(number) (DSP_COEFFICIENT_ROM + (number) * kTaps * kPositions)
TABLE uint16_t kFilters[] = {FILTER(0), FILTER(1), FILTER(2)};
