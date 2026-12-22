#include "Musyx.h"

typedef struct {
  uint16_t jump;
  Function handler;
} Vector;

__attribute__((dsp_code(0))) const Vector kVectors[DSP_VECTOR_COUNT] = {
    {DSP_OPCODE_NOP, 0}, /* the ROM starts the program after these */
    [DSP_STACK_OVERFLOW] = {DSP_OPCODE_JUMP, OnStackOverflow},
    [DSP_INTERRUPT_2] = {DSP_OPCODE_JUMP, OnInterrupt2},
    [DSP_ACCELERATOR_READ_END] = {DSP_OPCODE_JUMP, OnReadEnd},
    [DSP_ACCELERATOR_WRITE_END] = {DSP_OPCODE_JUMP, OnWriteEnd},
    [DSP_ACCELERATOR_SAMPLE_END] = {DSP_OPCODE_JUMP, OnSampleEnd},
    [DSP_INTERRUPT_6] = {DSP_OPCODE_JUMP, OnInterrupt6},
    [DSP_CPU_MAIL] = {DSP_OPCODE_JUMP, OnCpuMail},
};
