# Builds the DSP program of every version from the same sources with gc-audiator
# (https://github.com/PrimeDecomp/gc-audiator). Works on its own, or with MUSYX_BUILD_DSP. The tests
# compare the checksums of the programs with those of the originals. The programs called fixed-* are
# without the bugs of the originals.
cmake_minimum_required(VERSION 3.21)
project(MusyXDsp NONE)

enable_testing()

# Set GC_AUDIATOR_DIR to its bin or build folder if it is not in the path.
set(GC_AUDIATOR_DIR "" CACHE PATH "The folder with gc-dspcc and gc-dspld")
find_program(GC_DSPCC gc-dspcc HINTS "${GC_AUDIATOR_DIR}" REQUIRED)
find_program(GC_DSPLD gc-dspld HINTS "${GC_AUDIATOR_DIR}" REQUIRED)
set(MUSYX_DSP_OPTIMIZATION 2 CACHE STRING "The optimization level of the DSP program: 1, 2, 3, s or z")

# Functions are in the program in this order.
set(MUSYX_DSP_SOURCES Vectors.c Main.c Compressor.c Studio.c Voice.c Buses.c Sources.c Mixers.c
    Tables.c Surround.c Interrupts.c NextProgram.c)
get_filename_component(MUSYX_DSP_INCLUDE "${CMAKE_CURRENT_SOURCE_DIR}/../../../include" ABSOLUTE)

# Adds the program OUTPUT.bin of a version. More arguments go to the compiler.
function(musyx_add_dsp_program output version)
  string(REPLACE "." ";" parts ${version})
  list(GET parts 0 major)
  list(GET parts 1 minor)
  list(GET parts 2 patch)

  set(folder "${CMAKE_CURRENT_BINARY_DIR}/${output}")
  file(MAKE_DIRECTORY "${folder}")
  foreach(source IN LISTS MUSYX_DSP_SOURCES)
    get_filename_component(name ${source} NAME_WE)
    set(object "${folder}/${name}.o")
    add_custom_command(OUTPUT "${object}"
        COMMAND "${GC_DSPCC}" -O${MUSYX_DSP_OPTIMIZATION} "-I${MUSYX_DSP_INCLUDE}"
                -DMUSY_VERSION_MAJOR=${major} -DMUSY_VERSION_MINOR=${minor}
                -DMUSY_VERSION_PATCH=${patch} ${ARGN}
                -c "${CMAKE_CURRENT_SOURCE_DIR}/${source}" -o "${object}"
        DEPENDS ${source} Musyx.h Protocol.h "${MUSYX_DSP_INCLUDE}/musyx/version.h" "${GC_DSPCC}"
        COMMENT "Compiling ${source} for the DSP (${output})"
        VERBATIM)
    list(APPEND objects "${object}")
  endforeach()

  set(program "${CMAKE_CURRENT_BINARY_DIR}/${output}.bin")
  add_custom_command(OUTPUT "${program}"
      COMMAND "${GC_DSPLD}" ${objects} -o "${program}"
      DEPENDS ${objects} "${GC_DSPLD}"
      COMMENT "Linking the DSP program ${output}"
      VERBATIM)
  add_custom_target(musyx-dsp-${output} ALL DEPENDS "${program}")
endfunction()

# Adds the program of a version, a test that it is the original one, and the program without the bugs.
function(musyx_add_original_dsp_program version sha1)
  musyx_add_dsp_program(${version} ${version})
  musyx_add_dsp_program(fixed-${version} ${version} -DMUSY_FIX_DSP_BUGS=1)
  add_test(NAME musyx-dsp-${version}
      COMMAND "${CMAKE_COMMAND}" "-DFILE=${CMAKE_CURRENT_BINARY_DIR}/${version}.bin" -DSHA1=${sha1}
              -P "${CMAKE_CURRENT_SOURCE_DIR}/CheckSha1.cmake")
endfunction()

# 1.5.0 to 2.0.0 have the same one, and the numbers of the last two are ours.
musyx_add_original_dsp_program(1.5.0 badc6015333328edb10e72f25b5afbf3ef903090)
musyx_add_original_dsp_program(1.5.3 badc6015333328edb10e72f25b5afbf3ef903090)
musyx_add_original_dsp_program(2.0.0 badc6015333328edb10e72f25b5afbf3ef903090)
musyx_add_original_dsp_program(2.0.1 bc1736817a14b21ccbf73ad68fda57f843781aae)
musyx_add_original_dsp_program(2.0.3 bc1e0a7509a63e7ce63044becc8d671fa7c744e5)
musyx_add_original_dsp_program(2.0.4 3744c382c89842d49d68831c2b067ec7e8643244)
musyx_add_original_dsp_program(2.0.5 248f384251f4928abd71e607ebb5fe075104ad2c)
