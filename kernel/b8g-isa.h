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
#ifndef B8G_KERNEL_ISA_H
#define B8G_KERNEL_ISA_H

#include "b8g-kernel.h"

#ifdef __cplusplus
extern "C" {
#endif

typedef enum b8g_isa_op {
  B8G_OP_HALT    = 0x00,
  B8G_OP_MOVI    = 0x01, /* r[rd] = imm14                                   */
  B8G_OP_ADD     = 0x02, /* r[rd] = r[ra] + r[rb]                           */
  B8G_OP_SUB     = 0x03, /* r[rd] = r[ra] - r[rb]                           */
  B8G_OP_MUL     = 0x04, /* r[rd] = r[ra] * r[rb]                           */
  B8G_OP_AND     = 0x05, /* r[rd] = r[ra] & r[rb]                           */
  B8G_OP_OR      = 0x06, /* r[rd] = r[ra] | r[rb]                           */
  B8G_OP_XOR     = 0x07, /* r[rd] = r[ra] ^ r[rb]                           */
  B8G_OP_MOV     = 0x08, /* r[rd] = r[ra]                                   */
  B8G_OP_SHL     = 0x09, /* r[rd] = r[ra] << (r[rb] & 63)                   */
  B8G_OP_SHR     = 0x0A, /* r[rd] = r[ra] >> (r[rb] & 63) (logical)         */
  B8G_OP_CLD     = 0x10, /* r[rd] = *(u64*)(c[ra].base + r[rb] + imm14)     */
  B8G_OP_CST     = 0x11, /* *(u64*)(c[ra].base + r[rb] + imm14) = r[rd]     */
  B8G_OP_CNARROW = 0x12, /* c[rd] = c[ra] with mask &= r[rb]                */
  B8G_OP_CWIPE   = 0x13, /* zero c[ra] RAM in place and clear c[ra].tag     */
  B8G_OP_GATE    = 0x20, /* r[rd] = (((r[ra] & r[rb]) ^ r[rb]) == 0) ? 1:0  */
  B8G_OP_KICK    = 0x21, /* r[rd] = kernel.kick_ring(max_ops = imm14)       */
  B8G_OP_JMP     = 0x28, /* pc = imm14                                      */
  B8G_OP_BEQ     = 0x29, /* if (r[ra] == r[rb]) pc = imm14                  */
  B8G_OP_BNE     = 0x2A, /* if (r[ra] != r[rb]) pc = imm14                  */
  B8G_OP_BLT     = 0x2B, /* if (r[ra] <  r[rb]) pc = imm14                  */
  B8G_OP_CALL    = 0x2C, /* push (pc + 1) onto call_stack; pc = imm14       */
  B8G_OP_RET     = 0x2D, /* if (call_sp == 0) HALTED; else pc = pop()       */
  B8G_OP_QMUL    = 0x30, /* q[rd] = q[ra] * q[rb]  (Hamilton product on S^3)*/
  B8G_OP_QCONJ   = 0x31  /* q[rd] = q[ra]*         (exact inverse on S^3)   */
} b8g_isa_op_t;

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

#endif /* B8G_KERNEL_ISA_H */
