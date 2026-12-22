# The MusyX DSP program

The program that MusyX runs on the audio DSP of the GameCube and Wii. For every 5 ms frame it reads a
list of commands from `salBuildCommandList` (`runtime/hw_dspctrl.c`), plays and mixes the voices, and
writes the result for the audio interface. The source is C for
[gc-audiator](https://github.com/PrimeDecomp/gc-audiator), and compiles to exactly the original
programs:

| `MUSY_VERSION` | Program                                                                            |
|----------------|------------------------------------------------------------------------------------|
| 1.5.0 to 2.0.0 | One program for all of them                                                        |
| 2.0.1          | Adds a compressor, a low-pass filter for voices, and separate mixers for every bus |
| 2.0.3          | Counts the loops of all streams, not only of ADPCM ones                            |
| 2.0.4          | Better linear resampling                                                           |
| 2.0.5          | Without voices that are not resampled, and without surround encoding               |

2.0.4 is from the prototype of Metroid Prime 3, and 2.0.5 from Metroid Prime Trilogy. Their numbers
are not official, and the runtime still calls Trilogy 2.0.4.

## Building

```sh
cmake -S src/musyx/dsp -B build/dsp -DGC_AUDIATOR_DIR=/path/to/gc-audiator/bin
cmake --build build/dsp
ctest --test-dir build/dsp
```

This makes a `.bin` for every version, and the tests compare their checksums with the originals. The
same works from the root of the repository with `-DMUSYX_BUILD_DSP=ON`. `MUSYX_DSP_OPTIMIZATION` sets
the optimization level: 1, 2, 3, s or z, which all match.

## Source files

| File                         | Contents                                                              |
|------------------------------|-----------------------------------------------------------------------|
| `Main.c`, `Vectors.c`        | Start, mails, and the loop that runs the commands                     |
| `Studio.c`, `Buses.c`        | Starting a studio's buses, and mixing, storing and sending them       |
| `Voice.c`, `Sources.c`       | Voices: parameters, envelopes and delays; decoding and resampling     |
| `Mixers.c`, `Tables.c`       | Mixing a voice into the buses, and the tables that choose how         |
| `Compressor.c`, `Surround.c` | Limiting the volume of the output, and encoding surround              |
| `Interrupts.c`               | Interrupts of the accelerator and others                              |
| `NextProgram.c`              | Handing the DSP to another program, such as the one for memory cards  |
| `Musyx.h`, `Protocol.h`      | The structures shared with the CPU, data memory, and the mails        |

## Credits

- [Dolphin](https://github.com/dolphin-emu/dolphin): the names and meanings of the commands, from its
  [AX emulation](https://github.com/dolphin-emu/dolphin/blob/master/Source/Core/Core/HW/DSPHLE/UCodes/AX.h)
