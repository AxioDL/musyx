// Chorus of the DSP backend, from the PC version of 2004

#include "musyx/musyx.h"

#include "musyx/assert.h"
#include "musyx/sal.h"

#include "../hw_pcdsp_internal.h"

#define SAMPLES 160 // of a frame

// Coefficients of the resampler in 1.15 format: 128 phases, four taps
const s32 rsmpTab12khz[128][4] = {
    {3195, 26287, 3329, -32},   {3064, 26281, 3467, -34},   {2936, 26270, 3608, -38},
    {2811, 26253, 3751, -42},   {2688, 26230, 3897, -46},   {2568, 26202, 4046, -50},
    {2451, 26169, 4199, -54},   {2338, 26130, 4354, -58},   {2227, 26085, 4512, -63},
    {2120, 26035, 4673, -67},   {2015, 25980, 4837, -72},   {1912, 25919, 5004, -76},
    {1813, 25852, 5174, -81},   {1716, 25780, 5347, -87},   {1622, 25704, 5522, -92},
    {1531, 25621, 5701, -98},   {1442, 25533, 5882, -103},  {1357, 25440, 6066, -109},
    {1274, 25342, 6253, -115},  {1193, 25239, 6442, -121},  {1115, 25131, 6635, -127},
    {1040, 25018, 6830, -133},  {967, 24899, 7027, -140},   {897, 24776, 7227, -146},
    {829, 24648, 7430, -153},   {764, 24516, 7635, -159},   {701, 24379, 7842, -166},
    {641, 24237, 8052, -174},   {583, 24091, 8264, -181},   {526, 23940, 8478, -187},
    {472, 23785, 8695, -194},   {420, 23626, 8914, -202},   {371, 23462, 9135, -209},
    {324, 23295, 9358, -215},   {279, 23123, 9583, -222},   {236, 22948, 9809, -230},
    {194, 22769, 10038, -237},  {154, 22586, 10269, -243},  {117, 22399, 10501, -250},
    {81, 22208, 10735, -258},   {47, 22015, 10970, -265},   {15, 21818, 11206, -271},
    {-16, 21618, 11444, -277},  {-44, 21415, 11684, -283},  {-71, 21208, 11924, -290},
    {-97, 20999, 12166, -296},  {-121, 20786, 12409, -302}, {-143, 20571, 12653, -306},
    {-163, 20354, 12898, -311}, {-183, 20134, 13143, -316}, {-201, 19911, 13389, -321},
    {-218, 19686, 13635, -325}, {-234, 19459, 13882, -328}, {-248, 19230, 14130, -332},
    {-261, 18998, 14377, -335}, {-273, 18765, 14625, -337}, {-284, 18531, 14873, -339},
    {-294, 18295, 15121, -341}, {-302, 18057, 15369, -341}, {-310, 17817, 15617, -341},
    {-317, 17577, 15864, -340}, {-323, 17335, 16111, -340}, {-328, 17092, 16357, -338},
    {-332, 16848, 16603, -336}, {-336, 16603, 16848, -332}, {-338, 16357, 17092, -328},
    {-340, 16111, 17335, -323}, {-340, 15864, 17577, -317}, {-341, 15617, 17817, -310},
    {-341, 15369, 18057, -302}, {-341, 15121, 18295, -294}, {-339, 14873, 18531, -284},
    {-337, 14625, 18765, -273}, {-335, 14377, 18998, -261}, {-332, 14130, 19230, -248},
    {-328, 13882, 19459, -234}, {-325, 13635, 19686, -218}, {-321, 13389, 19911, -201},
    {-316, 13143, 20134, -183}, {-311, 12898, 20354, -163}, {-306, 12653, 20571, -143},
    {-302, 12409, 20786, -121}, {-296, 12166, 20999, -97},  {-290, 11924, 21208, -71},
    {-283, 11684, 21415, -44},  {-277, 11444, 21618, -16},  {-271, 11206, 21818, 15},
    {-265, 10970, 22015, 47},   {-258, 10735, 22208, 81},   {-250, 10501, 22399, 117},
    {-243, 10269, 22586, 154},  {-237, 10038, 22769, 194},  {-230, 9809, 22948, 236},
    {-222, 9583, 23123, 279},   {-215, 9358, 23295, 324},   {-209, 9135, 23462, 371},
    {-202, 8914, 23626, 420},   {-194, 8695, 23785, 472},   {-187, 8478, 23940, 526},
    {-181, 8264, 24091, 583},   {-174, 8052, 24237, 641},   {-166, 7842, 24379, 701},
    {-159, 7635, 24516, 764},   {-153, 7430, 24648, 829},   {-146, 7227, 24776, 897},
    {-140, 7027, 24899, 967},   {-133, 6830, 25018, 1040},  {-127, 6635, 25131, 1115},
    {-121, 6442, 25239, 1193},  {-115, 6253, 25342, 1274},  {-109, 6066, 25440, 1357},
    {-103, 5882, 25533, 1442},  {-98, 5701, 25621, 1531},   {-92, 5522, 25704, 1622},
    {-87, 5347, 25780, 1716},   {-81, 5174, 25852, 1813},   {-76, 5004, 25919, 1912},
    {-72, 4837, 25980, 2015},   {-67, 4673, 26035, 2120},   {-63, 4512, 26085, 2227},
    {-58, 4354, 26130, 2338},   {-54, 4199, 26169, 2451},   {-50, 4046, 26202, 2568},
    {-46, 3897, 26230, 2688},   {-42, 3751, 26253, 2811},   {-38, 3608, 26270, 2936},
    {-34, 3467, 26281, 3064},   {-32, 3329, 26287, 3195},
};

// Next position in the ring of three frames
static s32 NextSample(_SND_CHORUS_SRCINFO *src) {
  if (++src->posHi == src->trigger) {
    src->posHi = src->target;
  }
  return src->smpBase[src->posHi];
}

// skip: whole samples per output sample, the fraction is added to them
static void Resample(_SND_CHORUS_SRCINFO *src, u32 skip) {
  s32 s[4];
  u32 i;
  u32 n;
  u32 last;
  const s32 *coef;

  s[0] = src->old[0];
  s[1] = src->old[1];
  s[2] = src->old[2];
  s[3] = src->smpBase[src->posHi];
  for (i = 0; i < SAMPLES; ++i) {
    coef = rsmpTab12khz[src->posLo >> 25];
    src->dest[i] = (s32)(((s64)s[0] * coef[0] + (s64)s[1] * coef[1] + (s64)s[2] * coef[2] +
                          (s64)s[3] * coef[3]) >>
                         15);
    last = src->posLo;
    src->posLo += src->pitchLo;
    for (n = skip + (src->posLo < last); n != 0; --n) {
      s[0] = s[1];
      s[1] = s[2];
      s[2] = s[3];
      s[3] = NextSample(src);
    }
  }
  src->old[0] = s[0];
  src->old[1] = s[1];
  src->old[2] = s[2];
}

static void do_src1(_SND_CHORUS_SRCINFO *src) { Resample(src, 0); }
static void do_src2(_SND_CHORUS_SRCINFO *src) { Resample(src, 1); }

void sndAuxCallbackChorus(u8 reason, SND_AUX_INFO *info, void *user) {
  SND_AUX_CHORUS *c;
  s32 *leftD, *rightD, *surD, *leftS, *rightS, *surS;
  u32 i;
  u8 nextCurrentLast;
  switch (reason) {
  case SND_AUX_REASON_BUFFERUPDATE:
    c = (SND_AUX_CHORUS *)user;
    nextCurrentLast = (c->work.currentLast + 1) % 3;
    leftD = c->work.lastLeft[nextCurrentLast];
    rightD = c->work.lastRight[nextCurrentLast];
    surD = c->work.lastSur[nextCurrentLast];
    leftS = info->data.bufferUpdate.left;
    rightS = info->data.bufferUpdate.right;
    surS = info->data.bufferUpdate.surround;

    for (i = 0; i < 160; ++i) {
      *leftD++ = *leftS++;
      *rightD++ = *rightS++;
      *surD++ = *surS++;
    }

    c->work.src.pitchHi = (c->work.pitchOffset >> 0x10) + 1;
    c->work.src.pitchLo = (u32)c->work.pitchOffset << 16;
    if (--c->work.pitchOffsetPeriodCount == 0) {
      c->work.pitchOffsetPeriodCount = c->work.pitchOffsetPeriod;
      c->work.pitchOffset = -c->work.pitchOffset;
    }

    for (i = 0; i < 3; ++i) {
      c->work.src.posHi = c->work.currentPosHi;
      c->work.src.posLo = c->work.currentPosLo;
      switch (i) {
      case 0:
        c->work.src.smpBase = c->work.lastLeft[0];
        c->work.src.dest = info->data.bufferUpdate.left;
        c->work.src.old = c->work.oldLeft;
        break;
      case 1:
        c->work.src.smpBase = c->work.lastRight[0];
        c->work.src.dest = info->data.bufferUpdate.right;
        c->work.src.old = c->work.oldRight;
        break;
      case 2:
        c->work.src.smpBase = c->work.lastSur[0];
        c->work.src.dest = info->data.bufferUpdate.surround;
        c->work.src.old = c->work.oldSur;
        break;
      }

      switch (c->work.src.pitchHi) {
      case 0:
        do_src1(&c->work.src);
        break;
      case 1:
        do_src2(&c->work.src);
        break;
      }
    }

    c->work.currentPosHi = c->work.src.posHi % 480;
    c->work.currentPosLo = c->work.src.posLo;
    c->work.currentLast = nextCurrentLast;
    break;
  case SND_AUX_REASON_PARAMETERUPDATE:
    break;
  default:
    MUSY_ASSERT(FALSE);
    break;
  }
}

bool sndAuxCallbackUpdateSettingsChorus(SND_AUX_CHORUS *ch) {
  ch->work.currentPosHi = 0x140 - (ch->baseDelay - 5) * 32;
  ch->work.currentPosLo = 0;
  ch->work.currentPosHi = (ch->work.currentPosHi + (ch->work.currentLast - 1) * 0xa0) % 0x1e0;
  ch->work.pitchOffsetPeriod = ((ch->period / 5) + 1) & ~1;
  ch->work.pitchOffsetPeriodCount = (u32)ch->work.pitchOffsetPeriod >> 1;
  ch->work.pitchOffset = (ch->variation << 16) / (ch->work.pitchOffsetPeriod * 5);
  return TRUE;
}

bool sndAuxCallbackPrepareChorus(SND_AUX_CHORUS *chorus) {
  u32 i;
  s32 *lastLeft;
  s32 *lastRight;
  s32 *lastSur;

  chorus->work.lastLeft[0] = (s32 *)salMalloc(0x1680);

  if (chorus->work.lastLeft[0] != NULL) {
    chorus->work.lastRight[0] = chorus->work.lastLeft[0] + 0x1e0;
    chorus->work.lastSur[0] = chorus->work.lastRight[0] + 0x1e0;

    for (i = 1; i < 3; ++i) {
      chorus->work.lastLeft[i] = chorus->work.lastLeft[0] + i * 0xa0;
      chorus->work.lastRight[i] = chorus->work.lastRight[0] + i * 0xa0;
      chorus->work.lastSur[i] = chorus->work.lastSur[0] + i * 0xa0;
    }

    lastLeft = chorus->work.lastLeft[0];
    lastRight = chorus->work.lastRight[0];
    lastSur = chorus->work.lastSur[0];
    for (i = 0; i < 0x140; i += 1) {
      *lastLeft++ = 0;
      *lastRight++ = 0;
      *lastSur++ = 0;
    }

    chorus->work.currentLast = 1;
    chorus->work.oldLeft[0] = chorus->work.oldLeft[1] = chorus->work.oldLeft[2] =
        chorus->work.oldLeft[3] = 0;
    chorus->work.oldRight[0] = chorus->work.oldRight[1] = chorus->work.oldRight[2] =
        chorus->work.oldRight[3] = 0;
    chorus->work.oldSur[0] = chorus->work.oldSur[1] = chorus->work.oldSur[2] =
        chorus->work.oldSur[3] = 0;
    chorus->work.src.trigger = 480;
    chorus->work.src.target = 0;
    return sndAuxCallbackUpdateSettingsChorus(chorus);
  }
  return FALSE;
}

bool sndAuxCallbackShutdownChorus(SND_AUX_CHORUS *ch) {
  salFree(ch->work.lastLeft[0]);
  return TRUE;
}
