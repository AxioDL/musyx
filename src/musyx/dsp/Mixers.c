#include "Musyx.h"

/* These add a block of a voice to the buses. Every version has a function for each combination that
 * it supports, and the ROM does the work. A member of mix, targets and last has the same name.
 *
 * Ramp is for volumes that change, which takes longer. */

/* One channel, or two at once. `samples` is where the block is: with a delay, the channels differ.
 */
#define MIX_ONE(channel, samples)                                                                  \
  do {                                                                                             \
    uint16_t from DSP_REG("AR0");                                                                  \
    uint16_t volume DSP_REG("AR1");                                                                \
    uint16_t to DSP_REG("AR2");                                                                    \
    uint16_t sums DSP_REG("AR3");                                                                  \
    uint16_t last DSP_REG("AX0.L");                                                                \
    from = gWork.state.samples;                                                                    \
    volume = ADDRESS_OF(voice.mix.channel);                                                        \
    to = gWork.state.targets.channel;                                                              \
    sums = to;                                                                                     \
    DspRomMix();                                                                                   \
    gWork.voice.last.channel = last;                                                               \
  } while (0)
#define RAMP_ONE_ONLY(channel, samples)                                                            \
  do {                                                                                             \
    uint16_t from DSP_REG("AR0");                                                                  \
    uint16_t volume DSP_REG("AR1");                                                                \
    uint16_t to DSP_REG("AR2");                                                                    \
    uint16_t ramp DSP_REG("AR3");                                                                  \
    from = gWork.state.samples;                                                                    \
    volume = ADDRESS_OF(voice.mix.channel);                                                        \
    to = gWork.state.targets.channel;                                                              \
    ramp = ADDRESS_OF(scratch);                                                                    \
    DspRomMixRamp();                                                                               \
  } while (0)
#define RAMP_ONE(channel, samples)                                                                 \
  do {                                                                                             \
    uint16_t last DSP_REG("AX0.L");                                                                \
    RAMP_ONE_ONLY(channel, samples);                                                               \
    gWork.voice.last.channel = last;                                                               \
  } while (0)

/* `secondSamples` is where the block for the second channel is. */
#define SAME_SAMPLES from
#define MIX_TWO(first, second, samples, secondSamples)                                             \
  do {                                                                                             \
    uint16_t from DSP_REG("AR0");                                                                  \
    uint16_t volumes DSP_REG("AR1");                                                               \
    uint16_t to DSP_REG("AR2");                                                                    \
    uint16_t sums DSP_REG("AR3");                                                                  \
    uint16_t secondFrom DSP_REG("IX0");                                                            \
    uint16_t secondTo DSP_REG("IX1");                                                              \
    uint16_t last DSP_REG("AX0.L");                                                                \
    uint16_t secondLast DSP_REG("AX1.H");                                                          \
    from = gWork.state.samples;                                                                    \
    volumes = ADDRESS_OF(voice.mix.first);                                                         \
    to = gWork.state.targets.first;                                                                \
    sums = to;                                                                                     \
    secondFrom = secondSamples;                                                                    \
    secondTo = gWork.state.targets.second;                                                         \
    DspRomMixTwo();                                                                                \
    gWork.voice.last.first = last;                                                                 \
    gWork.voice.last.second = secondLast;                                                          \
  } while (0)
/* `secondRegister` should always be secondFrom, but the original has a mistake in one place. */
#define RAMP_TWO_WITH(secondRegister, first, second, samples, secondSamples)                       \
  do {                                                                                             \
    uint16_t from DSP_REG("AR0");                                                                  \
    uint16_t volumes DSP_REG("AR1");                                                               \
    uint16_t to DSP_REG("AR2");                                                                    \
    uint16_t ramps DSP_REG("AR3");                                                                 \
    uint16_t secondFrom DSP_REG("IX0");                                                            \
    uint16_t secondTo DSP_REG("IX1");                                                              \
    uint16_t last DSP_REG("AX0.L");                                                                \
    uint16_t secondLast DSP_REG("AX1.H");                                                          \
    from = gWork.state.samples;                                                                    \
    volumes = ADDRESS_OF(voice.mix.first);                                                         \
    to = gWork.state.targets.first;                                                                \
    ramps = ADDRESS_OF(scratch);                                                                   \
    secondRegister = secondSamples;                                                                \
    secondTo = gWork.state.targets.second;                                                         \
    DspRomMixTwoRamp();                                                                            \
    gWork.voice.last.first = last;                                                                 \
    gWork.voice.last.second = secondLast;                                                          \
  } while (0)
#define RAMP_TWO(first, second, samples, secondSamples)                                            \
  RAMP_TWO_WITH(secondFrom, first, second, samples, secondSamples)

#if MUSY_VERSION >= MUSY_VERSION_CHECK(2, 0, 1)

void MixNothing(void) {}

/* The main bus. */

void MixLeft(void) { MIX_ONE(left, left); }

void MixRight(void) { MIX_ONE(right, right); }

void MixBoth(void) { MIX_TWO(left, right, left, gWork.state.right); }

void MixSurround(void) { MIX_ONE(surround, center); }

void MixLeftAndSurround(void) {
  MIX_ONE(left, left);
  MIX_ONE(surround, center);
}

void MixRightAndSurround(void) {
  MIX_ONE(right, right);
  MIX_ONE(surround, center);
}

void MixBothAndSurround(void) {
  MIX_TWO(left, right, left, gWork.state.right);
  MIX_ONE(surround, center);
}

void RampLeft(void) { RAMP_ONE(left, left); }

void RampRight(void) { RAMP_ONE(right, right); }

void RampBoth(void) { RAMP_TWO(left, right, left, gWork.state.right); }

void RampSurround(void) { RAMP_ONE(surround, center); }

void RampLeftAndSurround(void) {
  RAMP_ONE(left, left);
  RAMP_ONE(surround, center);
}

void RampRightAndSurround(void) {
  RAMP_ONE(right, right);
  RAMP_ONE(surround, center);
}

void RampBothAndSurround(void) {
  RAMP_TWO(left, right, left, gWork.state.right);
  RAMP_ONE(surround, center);
}

/* Bus A. With the surround channel, that goes first. */

void MixAuxALeft(void) { MIX_ONE(auxALeft, left); }

void MixAuxARight(void) { MIX_ONE(auxARight, right); }

void MixAuxABoth(void) { MIX_TWO(auxALeft, auxARight, left, gWork.state.right); }

void RampAuxALeft(void) { RAMP_ONE(auxALeft, left); }

void RampAuxARight(void) { RAMP_ONE(auxARight, right); }

void RampAuxABoth(void) { RAMP_TWO(auxALeft, auxARight, left, gWork.state.right); }

void MixAuxASurround(void) { MIX_ONE(auxASurround, center); }

void MixAuxASurroundThenMixLeft(void) {
  MIX_ONE(auxASurround, center);
  GO_TO MixAuxALeft();
}

void MixAuxASurroundThenMixRight(void) {
  MIX_ONE(auxASurround, center);
  GO_TO MixAuxARight();
}

void MixAuxASurroundThenMixBoth(void) {
  MIX_ONE(auxASurround, center);
  GO_TO MixAuxABoth();
}

void MixAuxASurroundThenRampLeft(void) {
  MIX_ONE(auxASurround, center);
  GO_TO RampAuxALeft();
}

void MixAuxASurroundThenRampRight(void) {
  MIX_ONE(auxASurround, center);
  GO_TO RampAuxARight();
}

void MixAuxASurroundThenRampBoth(void) {
  MIX_ONE(auxASurround, center);
  GO_TO RampAuxABoth();
}

void RampAuxASurround(void) { RAMP_ONE(auxASurround, center); }

void RampAuxASurroundThenMixLeft(void) {
  RAMP_ONE(auxASurround, center);
  GO_TO MixAuxALeft();
}

void RampAuxASurroundThenMixRight(void) {
  RAMP_ONE(auxASurround, center);
  GO_TO MixAuxARight();
}

void RampAuxASurroundThenMixBoth(void) {
  RAMP_ONE(auxASurround, center);
  GO_TO MixAuxABoth();
}

void RampAuxASurroundThenRampLeft(void) {
  RAMP_ONE(auxASurround, center);
  GO_TO RampAuxALeft();
}

void RampAuxASurroundThenRampRight(void) {
  RAMP_ONE(auxASurround, center);
  GO_TO RampAuxARight();
}

void RampAuxASurroundThenRampBoth(void) {
  RAMP_ONE(auxASurround, center);
  GO_TO RampAuxABoth();
}

/* Bus B. */

void MixAuxBLeft(void) { MIX_ONE(auxBLeft, left); }

void MixAuxBRight(void) { MIX_ONE(auxBRight, right); }

void MixAuxBBoth(void) { MIX_TWO(auxBLeft, auxBRight, left, gWork.state.right); }

void RampAuxBLeft(void) { RAMP_ONE(auxBLeft, left); }

void RampAuxBRight(void) { RAMP_ONE(auxBRight, right); }

void RampAuxBBoth(void) { RAMP_TWO(auxBLeft, auxBRight, left, gWork.state.right); }

void MixAuxBSurround(void) { MIX_ONE(auxBSurround, center); }

void MixAuxBSurroundThenMixLeft(void) {
  MIX_ONE(auxBSurround, center);
  GO_TO MixAuxBLeft();
}

void MixAuxBSurroundThenMixRight(void) {
  MIX_ONE(auxBSurround, center);
  GO_TO MixAuxBRight();
}

void MixAuxBSurroundThenMixBoth(void) {
  MIX_ONE(auxBSurround, center);
  GO_TO MixAuxBBoth();
}

void MixAuxBSurroundThenRampLeft(void) {
  MIX_ONE(auxBSurround, center);
  GO_TO RampAuxBLeft();
}

void MixAuxBSurroundThenRampRight(void) {
  MIX_ONE(auxBSurround, center);
  GO_TO RampAuxBRight();
}

void MixAuxBSurroundThenRampBoth(void) {
  MIX_ONE(auxBSurround, center);
  GO_TO RampAuxBBoth();
}

/* BUG: this one does not store the last sample, so the CPU fades out from an old one when the voice
 * stops, which can click. */
#if MUSY_FIX_DSP_BUGS
void RampAuxBSurround(void) { RAMP_ONE(auxBSurround, center); }
#else
void RampAuxBSurround(void) { RAMP_ONE_ONLY(auxBSurround, center); }
#endif

void RampAuxBSurroundThenMixLeft(void) {
  RAMP_ONE(auxBSurround, center);
  GO_TO MixAuxBLeft();
}

void RampAuxBSurroundThenMixRight(void) {
  RAMP_ONE(auxBSurround, center);
  GO_TO MixAuxBRight();
}

void RampAuxBSurroundThenMixBoth(void) {
  RAMP_ONE(auxBSurround, center);
  GO_TO MixAuxBBoth();
}

void RampAuxBSurroundThenRampLeft(void) {
  RAMP_ONE(auxBSurround, center);
  GO_TO RampAuxBLeft();
}

void RampAuxBSurroundThenRampRight(void) {
  RAMP_ONE(auxBSurround, center);
  GO_TO RampAuxBRight();
}

void RampAuxBSurroundThenRampBoth(void) {
  RAMP_ONE(auxBSurround, center);
  GO_TO RampAuxBBoth();
}

/* Bus B without a delay, for the speakers behind the listener. */

void MixAuxBLeftCenter(void) { MIX_ONE(auxBLeft, center); }

void MixAuxBRightCenter(void) { MIX_ONE(auxBRight, center); }

void MixAuxBBothCenter(void) { MIX_TWO(auxBLeft, auxBRight, center, gWork.state.center); }

void RampAuxBLeftCenter(void) { RAMP_ONE(auxBLeft, center); }

void RampAuxBRightCenter(void) { RAMP_ONE(auxBRight, center); }

void RampAuxBBothCenter(void) { RAMP_TWO(auxBLeft, auxBRight, center, gWork.state.center); }

void MixAuxBSurroundThenMixLeftCenter(void) {
  MIX_ONE(auxBSurround, center);
  GO_TO MixAuxBLeftCenter();
}

void MixAuxBSurroundThenMixRightCenter(void) {
  MIX_ONE(auxBSurround, center);
  GO_TO MixAuxBRightCenter();
}

void MixAuxBSurroundThenMixBothCenter(void) {
  MIX_ONE(auxBSurround, center);
  GO_TO MixAuxBBothCenter();
}

void MixAuxBSurroundThenRampLeftCenter(void) {
  MIX_ONE(auxBSurround, center);
  GO_TO RampAuxBLeftCenter();
}

void MixAuxBSurroundThenRampRightCenter(void) {
  MIX_ONE(auxBSurround, center);
  GO_TO RampAuxBRightCenter();
}

void MixAuxBSurroundThenRampBothCenter(void) {
  MIX_ONE(auxBSurround, center);
  GO_TO RampAuxBBothCenter();
}

void RampAuxBSurroundThenMixLeftCenter(void) {
  RAMP_ONE(auxBSurround, center);
  GO_TO MixAuxBLeftCenter();
}

void RampAuxBSurroundThenMixRightCenter(void) {
  RAMP_ONE(auxBSurround, center);
  GO_TO MixAuxBRightCenter();
}

void RampAuxBSurroundThenMixBothCenter(void) {
  RAMP_ONE(auxBSurround, center);
  GO_TO MixAuxBBothCenter();
}

void RampAuxBSurroundThenRampLeftCenter(void) {
  RAMP_ONE(auxBSurround, center);
  GO_TO RampAuxBLeftCenter();
}

void RampAuxBSurroundThenRampRightCenter(void) {
  RAMP_ONE(auxBSurround, center);
  GO_TO RampAuxBRightCenter();
}

void RampAuxBSurroundThenRampBothCenter(void) {
  RAMP_ONE(auxBSurround, center);
  GO_TO RampAuxBBothCenter();
}

#else

void MixMain(void) { MIX_TWO(left, right, left, gWork.state.right); }

void MixMainA(void) {
  MIX_TWO(left, right, left, gWork.state.right);
  MIX_TWO(auxALeft, auxARight, left, gWork.state.right);
}

void MixMainB(void) {
  MIX_TWO(left, right, left, gWork.state.right);
  MIX_TWO(auxBLeft, auxBRight, left, gWork.state.right);
}

void MixMainAB(void) {
  MIX_TWO(left, right, left, gWork.state.right);
  MIX_TWO(auxALeft, auxARight, left, gWork.state.right);
  MIX_TWO(auxBLeft, auxBRight, left, gWork.state.right);
}

void MixSurround(void) {
  MIX_TWO(left, right, left, gWork.state.right);
  MIX_ONE(surround, center);
}

void MixSurroundA(void) {
  MIX_TWO(left, right, left, gWork.state.right);
  MIX_TWO(auxALeft, auxARight, left, gWork.state.right);
  MIX_TWO(surround, auxASurround, center, SAME_SAMPLES);
}

void MixSurroundB(void) {
  MIX_TWO(left, right, left, gWork.state.right);
  MIX_TWO(auxBLeft, auxBRight, left, gWork.state.right);
  MIX_TWO(auxBSurround, surround, center, SAME_SAMPLES);
}

void MixSurroundAB(void) {
  MIX_TWO(left, right, left, gWork.state.right);
  MIX_TWO(auxALeft, auxARight, left, gWork.state.right);
  MIX_TWO(auxBLeft, auxBRight, left, gWork.state.right);
  MIX_TWO(surround, auxASurround, center, SAME_SAMPLES);
  MIX_ONE(auxBSurround, center);
}

void RampMain(void) { RAMP_TWO(left, right, left, gWork.state.right); }

void RampMainA(void) {
  RAMP_TWO(left, right, left, gWork.state.right);
  RAMP_TWO(auxALeft, auxARight, left, gWork.state.right);
}

void RampMainB(void) {
  RAMP_TWO(left, right, left, gWork.state.right);
  RAMP_TWO(auxBLeft, auxBRight, left, gWork.state.right);
}

void RampMainAB(void) {
  RAMP_TWO(left, right, left, gWork.state.right);
  RAMP_TWO(auxALeft, auxARight, left, gWork.state.right);
  RAMP_TWO(auxBLeft, auxBRight, left, gWork.state.right);
}

void RampSurround(void) {
  RAMP_TWO(left, right, left, gWork.state.right);
  RAMP_ONE(surround, center);
}

void RampSurroundA(void) {
  RAMP_TWO(left, right, left, gWork.state.right);
  RAMP_TWO(auxALeft, auxARight, left, gWork.state.right);
  RAMP_TWO(surround, auxASurround, center, SAME_SAMPLES);
}

void RampSurroundB(void) {
  RAMP_TWO(left, right, left, gWork.state.right);
  RAMP_TWO(auxBLeft, auxBRight, left, gWork.state.right);
  RAMP_TWO(auxBSurround, surround, center, SAME_SAMPLES);
}

/* BUG: this one sets the wrong register for the right side of bus A, so with a delay the left side
 * gets the samples of the right one. */
void RampSurroundAB(void) {
  RAMP_TWO(left, right, left, gWork.state.right);
#if MUSY_FIX_DSP_BUGS
  RAMP_TWO(auxALeft, auxARight, left, gWork.state.right);
#else
  RAMP_TWO_WITH(from, auxALeft, auxARight, left, gWork.state.right);
#endif
  RAMP_TWO(auxBLeft, auxBRight, left, gWork.state.right);
  RAMP_TWO(surround, auxASurround, center, SAME_SAMPLES);
  RAMP_ONE(auxBSurround, center);
}

/* For Dolby Pro Logic II. */

void MixMainCenterB(void) {
  MIX_TWO(left, right, left, gWork.state.right);
  MIX_TWO(auxBLeft, auxBRight, center, SAME_SAMPLES);
}

void MixMainCenterBA(void) {
  MIX_TWO(left, right, left, gWork.state.right);
  MIX_TWO(auxBLeft, auxBRight, center, SAME_SAMPLES);
  MIX_TWO(auxALeft, auxARight, left, gWork.state.right);
  MIX_ONE(auxASurround, center);
}

void RampMainCenterB(void) {
  RAMP_TWO(left, right, left, gWork.state.right);
  RAMP_TWO(auxBLeft, auxBRight, center, SAME_SAMPLES);
}

void RampMainCenterBA(void) {
  RAMP_TWO(left, right, left, gWork.state.right);
  RAMP_TWO(auxBLeft, auxBRight, center, SAME_SAMPLES);
  RAMP_TWO(auxALeft, auxARight, left, gWork.state.right);
  RAMP_ONE(auxASurround, center);
}

#endif
