/* SPDX-License-Identifier: BSD-3-Clause */
/*
 * b8g-isa.h - Executable 32-bit ISA specification for `--target=b8g-b8g`.
 *
 * A minimal, capability-native, post-Neumann CPU architecture designed to
 * lower cleanly onto software emulation today and FPGA/ASIC RTL tomorrow:
 *   - Split register file: 16x64-bit data regs (non-dereferenceable),
 *     8x hardware-tagged capability regs (`c0..c7`), 4x S^3 quaternion regs (`q0..q3`).
 *   - Fixed-width 32-bit instructions: [31:26 op][25:22 rd][21:18 ra][17:14 rb][13:0 imm14].
 *   - Hardware primitives: 1-cycle GATE, bounds/tag-checked CLD/CST, monotonic
 *     CNARROW, cache-line CWIPE, zero-trap ring KICK, and S^3 QMUL/QCONJ.
 */
#pragma once

#include "b8g-kernel.h"

#ifdef __cplusplus
extern "C" {
#endif

#define B8G_BOOTSTRAP_WANT_ISA 1
#include "../bootstrap-c/include/b8g-bootstrap.h"

static inline uint32_t b8g_insn(uint32_t op, uint32_t rd, uint32_t ra,
                                uint32_t rb, uint32_t imm14) {
  return ((op & 0x3Fu) << 26) | ((rd & 0xFu) << 22) | ((ra & 0xFu) << 18) |
         ((rb & 0xFu) << 14) | (imm14 & 0x3FFFu);
}

typedef enum b8g_cpu_trap {
  B8G_TRAP_NONE = 0,
  B8G_TRAP_HALTED = 1,
  B8G_TRAP_CAP_TAG = 2,    /* untagged / revoked capability dereference */
  B8G_TRAP_CAP_BOUNDS = 3, /* out-of-bounds capability memory access    */
  B8G_TRAP_BAD_OP = 4,     /* unknown opcode                            */
  B8G_TRAP_NO_RING = 5,    /* KICK executed with no attached ring       */
  B8G_TRAP_CALL_OVERFLOW = 6 /* call stack overflow (>= 32 frames)      */
} b8g_cpu_trap_t;

/* Hardware-tagged capability register (CHERI-inspired). */
typedef struct b8g_hw_cap {
  uint8_t *base;
  size_t len;
  uint64_t mask;
  uint32_t gen;
  bool tag;
} b8g_hw_cap_t;

/* Hardware S^3 quaternion register. */
typedef struct b8g_hw_quat {
  double w, x, y, z;
} b8g_hw_quat_t;

typedef struct b8g_cpu {
  uint64_t r[16];
  b8g_hw_cap_t c[8];
  b8g_hw_quat_t q[4];
  uint32_t pc;
  b8g_cpu_trap_t trap;
  uint32_t call_stack[32];
  uint32_t call_sp;

  /* Optional attached kernel + Mode B ring for hardware KICK instruction. */
  b8g_kernel_t *kernel;
  uint32_t task_id;
  b8g_task_arena_t *ext_arena;
  const b8g_ring_entry_t *sq;
  b8g_ring_entry_t *cq;
  uint32_t ring_cap;
} b8g_cpu_t;

void b8g_cpu_init(b8g_cpu_t *cpu);
void b8g_cpu_attach_ring(b8g_cpu_t *cpu, b8g_kernel_t *k, uint32_t task_id,
                         b8g_task_arena_t *ext_arena, const b8g_ring_entry_t *sq,
                         b8g_ring_entry_t *cq, uint32_t ring_cap);
b8g_cpu_trap_t b8g_cpu_step(b8g_cpu_t *cpu, const uint32_t *code, uint32_t code_len);
b8g_cpu_trap_t b8g_cpu_run(b8g_cpu_t *cpu, const uint32_t *code, uint32_t code_len,
                           uint32_t max_steps);

#ifdef __cplusplus
}
#endif

