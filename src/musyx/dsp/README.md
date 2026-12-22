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

## Bugs of the originals

They are marked with `BUG:` in the source, and fixed with `MUSY_FIX_DSP_BUGS`. The build also makes the
fixed programs, as `fixed-<version>.bin`. ✗ has the bug, – does not.

| Bug                                                                                              | File        | 1.5.0–2.0.0 | 2.0.1 | 2.0.3 | 2.0.4 | 2.0.5 |
| ------------------------------------------------------------------------------------------------ | ----------- | :---------: | :---: | :---: | :---: | :---: |
| Up to 12 bytes at the end of a second or later command list are lost, which mostly halts the DSP | `Studio.c`  |      ✗      |   ✗   |   ✗   |   ✗   |   ✗   |
| Linear resampling is wrong between samples that are more than 32767 apart                        | `Sources.c` |      ✗      |   ✗   |   ✗   |   ✗   |   ✗   |
| A silent voice with a delay stores the last block of the voice before it                         | `Voice.c`   |      ✗      |   ✗   |   ✗   |   ✗   |   ✗   |
| Linear resampling keeps wrong samples after a block with less than two new ones                  | `Sources.c` |      ✗      |   ✗   |   ✗   |   –   |   –   |
| Command 0x12, which does not exist, runs a mixer                                                 | `Main.c`    |      ✗      |   –   |   –   |   –   |   –   |
| Ramps with surround play the right side of bus A on the left if there is a delay                 | `Mixers.c`  |      ✗      |   –   |   –   |   –   |   –   |
| The compressor's first step is not set (the 2.0.4 runtime does not use it)                       | `Main.c`    |      –      |   ✗   |   ✗   |   ✗   |   ✗   |
| Volume ramps of bus B's surround do not store the last sample, which can click                   | `Mixers.c`  |      –      |   ✗   |   ✗   |   ✗   |   ✗   |
| Voices that are not resampled play what is left in the buffer                                    | `Sources.c` |      –      |   –   |   –   |   –   |   ✗   |

All were confirmed by running the originals in Dolphin's DSP interpreter, and are gone in the fixed
programs. The fixes were not tested on a console yet.

## Credits

- [Dolphin](https://github.com/dolphin-emu/dolphin): the names and meanings of the commands, from its
  [AX emulation](https://github.com/dolphin-emu/dolphin/blob/master/Source/Core/Core/HW/DSPHLE/UCodes/AX.h)
