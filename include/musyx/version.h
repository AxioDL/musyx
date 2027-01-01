#ifndef _MUSYX_VERSION
#define _MUSYX_VERSION

#if _DEBUG
#define MUSY_BUILD_DEBUG
#endif

#define MUSY_TARGET_PC 0
#define MUSY_TARGET_DOLPHIN 1
// PC as well, but the mixing is done by the DSP program: see musyx/pc_dsp.h
#define MUSY_TARGET_PC_DSP 2

#ifndef MUSY_TARGET
#define MUSY_TARGET MUSY_TARGET_PC
#endif

#ifndef MUSY_VERSION_CHECK
#define MUSY_VERSION_CHECK(major, minor, patch) ((major << 16) | (minor << 8) | (patch))
#endif

#ifndef MUSY_VERSION_MAJOR
#define MUSY_VERSION_MAJOR 2
#endif

#ifndef MUSY_VERSION_MINOR
#define MUSY_VERSION_MINOR 0
#endif

#ifndef MUSY_VERSION_PATCH
#define MUSY_VERSION_PATCH 0
#endif

#ifndef MUSY_VERSION
#define MUSY_VERSION MUSY_VERSION_CHECK(MUSY_VERSION_MAJOR, MUSY_VERSION_MINOR, MUSY_VERSION_PATCH)
#endif

#if MUSY_TARGET == MUSY_TARGET_PC_DSP && MUSY_VERSION != MUSY_VERSION_CHECK(2, 0, 3)
#error The DSP backend is the PC version of MusyX 2.0.3
#endif

#endif // _MUSYX_VERSION
