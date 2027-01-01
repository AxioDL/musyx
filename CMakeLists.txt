cmake_minimum_required(VERSION 3.21)
project(MusyX)

# The mixer is the PC backend for games. The other one executes the DSP program in software like the
# PC version in Factor 5's sound slave, for editors: see include/musyx/pc_dsp.h.
set(MUSYX_PC_BACKEND "mixer" CACHE STRING "PC backend: mixer or dsp")
set_property(CACHE MUSYX_PC_BACKEND PROPERTY STRINGS mixer dsp)
if (MUSYX_PC_BACKEND STREQUAL "mixer")
    set(MUSY_TARGET MUSY_TARGET_PC)
elseif (MUSYX_PC_BACKEND STREQUAL "dsp")
    set(MUSY_TARGET MUSY_TARGET_PC_DSP)
else ()
    message(FATAL_ERROR "MUSYX_PC_BACKEND is \"${MUSYX_PC_BACKEND}\", it has to be mixer or dsp")
endif ()

option(MUSYX_ENABLE_SDL "Build the optional SDL device adapter" ON)
option(MUSYX_BUILD_TESTS "Build PC backend tests" OFF)
option(MUSYX_BUILD_DSP "Build the DSP program with gc-audiator" OFF)
# The debugger is a PC-only runtime facility. The runtime instrumentation is
# part of MusyX, while debugger_core is intentionally client-side: applications
# may compile src/musyx/debugger/debugger_core.cpp and implement their own UI
# (Dear ImGui, Qt, a game editor, etc.) without MusyX depending on a UI toolkit.
option(MUSYX_ENABLE_DEBUGGER "Enable MusyX runtime debugger instrumentation (PC only)" OFF)

# The DSP backend only exists for 2.0.3.
if (MUSYX_PC_BACKEND STREQUAL "dsp" AND NOT DEFINED MUSYX_VERSION_PATCH)
    set(MUSYX_VERSION_PATCH 3 CACHE STRING "MusyX patch version")
endif ()

# Default to 2.0.0, but allow projects to use.
if (NOT DEFINED MUSYX_VERSION_MAJOR)
    set(MUSYX_VERSION_MAJOR 2 CACHE STRING "MusyX major version")
endif ()
if (NOT DEFINED MUSYX_VERSION_MINOR)
    set(MUSYX_VERSION_MINOR 0 CACHE STRING "MusyX minor version")
endif ()
if (NOT DEFINED MUSYX_VERSION_PATCH)
    set(MUSYX_VERSION_PATCH 0 CACHE STRING "MusyX patch version")
endif ()

set(CMAKE_C_STANDARD 11)
set(CMAKE_C_STANDARD_REQUIRED ON)
add_library(musyx STATIC
        src/musyx/runtime/seq.c
        src/musyx/runtime/synth.c
        src/musyx/runtime/seq_api.c
        src/musyx/runtime/snd_synthapi.c
        src/musyx/runtime/stream.c
        src/musyx/runtime/synthdata.c
        src/musyx/runtime/synthmacros.c
        src/musyx/runtime/synthvoice.c
        src/musyx/runtime/synth_ac.c
        src/musyx/runtime/synth_adsr.c
        src/musyx/runtime/synth_vsamples.c
        src/musyx/runtime/synth_dbtab.c
        src/musyx/runtime/s_data.c
        src/musyx/runtime/hw_dspctrl.c
        src/musyx/runtime/hw_volconv.c
        src/musyx/runtime/snd3d.c
        src/musyx/runtime/snd_init.c
        src/musyx/runtime/snd_math.c
        src/musyx/runtime/snd_midictrl.c
        src/musyx/runtime/snd_service.c
        src/musyx/runtime/hardware.c
        src/musyx/runtime/hw_memory.c
        src/musyx/runtime/CheapReverb/creverb_fx.c
        src/musyx/runtime/StdReverb/reverb_fx.c
        src/musyx/runtime/Delay/delay_fx.c
)

if (MUSYX_PC_BACKEND STREQUAL "dsp")
    target_sources(musyx PRIVATE
            src/musyx/runtime/hw_pcdsp.c
            src/musyx/runtime/hw_pcdsp_aram.c
            src/musyx/runtime/hw_pcdsp_memory.c
            src/musyx/runtime/hw_pcdsp_output.c
            src/musyx/runtime/PCDSP/chorus_fx.c
            src/musyx/runtime/PCDSP/creverb.c
            src/musyx/runtime/PCDSP/reverb.c
    )
    find_package(Threads REQUIRED)
    target_link_libraries(musyx PUBLIC Threads::Threads)
    if (NOT MSVC)
        # The code needs integers that wrap, and it uses memory with different types.
        target_compile_options(musyx PRIVATE -fwrapv -fno-strict-aliasing)
    endif ()
else ()
    target_sources(musyx PRIVATE
            src/musyx/runtime/hw_aramdma.c
            src/musyx/runtime/hw_dolphin.c
            src/musyx/runtime/hw_pc_output.c
            src/musyx/runtime/hw_pc_rate.c
            src/musyx/runtime/hw_pc_vsample.c
            src/musyx/runtime/hw_pc_song.c
            src/musyx/runtime/hw_pc_samples.c
            src/musyx/runtime/hw_pc_assets.c
            src/musyx/runtime/hw_pc_decode.c
            src/musyx/runtime/hw_pc.c
            src/musyx/runtime/hw_lib_dolphin.c
            src/musyx/runtime/CheapReverb/creverb.c
            src/musyx/runtime/StdReverb/reverb.c
            src/musyx/runtime/Chorus/chorus_fx.c
    )
endif ()

target_include_directories(musyx PUBLIC include)

if (MSVC)
    target_compile_definitions(musyx PRIVATE _USE_MATH_DEFINES)
    target_compile_options(musyx PRIVATE /experimental:c11atomics)
endif ()

target_compile_definitions(musyx PUBLIC
        MUSY_TARGET=${MUSY_TARGET}
        MUSY_VERSION_MAJOR=${MUSYX_VERSION_MAJOR}
        MUSY_VERSION_MINOR=${MUSYX_VERSION_MINOR}
        MUSY_VERSION_PATCH=${MUSYX_VERSION_PATCH}
        $<$<CONFIG:Debug>:_DEBUG>
        $<$<CONFIG:Release>:NDEBUG>
        $<$<CONFIG:RelWithDebInfo>:NDEBUG>
        $<$<CONFIG:MinSizeRel>:NDEBUG>)
set_target_properties(musyx PROPERTIES DEBUG_POSTFIX D)
set_target_properties(musyx PROPERTIES RELWITHDEBINFO_POSTFIX RD)
set_target_properties(musyx PROPERTIES MINSIZEREL_POSTFIX MIN)

if (MUSYX_PC_BACKEND STREQUAL "dsp")
    # The program plays the blocks of sndPCDspRender itself.
elseif (MUSYX_ENABLE_SDL)
    if (NOT TARGET SDL3::SDL3)
        find_package(SDL3 REQUIRED)
    endif ()
    target_sources(musyx PRIVATE src/musyx/runtime/hw_pc_sdl.c)
    target_link_libraries(musyx PRIVATE SDL3::SDL3)
else ()
    target_sources(musyx PRIVATE src/musyx/runtime/hw_pc_null.c)
endif ()
if (NOT MSVC AND NOT WIN32)
    target_link_libraries(musyx PUBLIC m)
endif ()
if (WIN32)
    target_compile_definitions(musyx PRIVATE _USE_MATH_DEFINES)
endif ()

if (MUSYX_ENABLE_DEBUGGER AND MUSYX_PC_BACKEND STREQUAL "mixer")
    target_sources(musyx
            PRIVATE
            src/musyx/debugger/debugger.c
            src/musyx/debugger/debugger_core.cpp
    )
    target_compile_definitions(musyx PUBLIC MUSYX_ENABLE_DEBUGGER=1)
endif()

if (MUSYX_BUILD_TESTS)
    enable_testing()
    if (MUSYX_PC_BACKEND STREQUAL "dsp")
        add_executable(musyx_pc_dsp test/pc_dsp.c)
        target_link_libraries(musyx_pc_dsp PRIVATE musyx)
        add_test(NAME musyx_pc_dsp COMMAND musyx_pc_dsp)
    else ()
        add_executable(musyx_pc_versions test/pc_versions.c)
        target_include_directories(musyx_pc_versions PRIVATE src/musyx/runtime)
        target_link_libraries(musyx_pc_versions PRIVATE musyx)
        add_test(NAME musyx_pc_versions COMMAND musyx_pc_versions)
    endif ()
endif ()

if (MUSYX_BUILD_DSP)
    enable_testing()
    add_subdirectory(src/musyx/dsp)
endif ()
