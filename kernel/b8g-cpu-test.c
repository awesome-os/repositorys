/* SPDX-License-Identifier: BSD-3-Clause */
/*
 * b8g-cpu-test.c - Tests for the `--target=b8g-b8g` capability ISA emulator.
 */
#include <assert.h>
#include <math.h>
#include <stdio.h>
#include <string.h>

#include "b8g-isa.h"

static uint32_t allow_gate(void *ctx, uint64_t lock, uint64_t mask) {
  (void)ctx; (void)lock; (void)mask;
  return B8G_GATE_ALLOW;
}

static uint32_t ring_add(void *ctx, b8g_ring_entry_t *e, void *arena) {
  (void)ctx; (void)arena;
  e->tag[0] += e->tag[1];
  return B8G_STATUS_OK;
}

int main(void) {
  /* 1. Capability memory + monotonic CNARROW + 1-cycle GATE + CWIPE */
  uint8_t arena_ram[32] = {0};
  b8g_cpu_t cpu;
  b8g_cpu_init(&cpu);
  cpu.c[0] = (b8g_hw_cap_t){ arena_ram, sizeof(arena_ram), 0xFFu, 1u, true };

  const uint32_t prog1[] = {
      b8g_insn(B8G_OP_MOVI, 1, 0, 0, 40),
      b8g_insn(B8G_OP_MOVI, 2, 0, 0, 2),
      b8g_insn(B8G_OP_ADD,  3, 1, 2, 0),      /* r3 = 42                       */
      b8g_insn(B8G_OP_CST,  3, 0, 0, 8),      /* c0[8..15] = 42                */
      b8g_insn(B8G_OP_CLD,  4, 0, 0, 8),      /* r4 = 42                       */
      b8g_insn(B8G_OP_MOVI, 5, 0, 0, 0x0Fu),
      b8g_insn(B8G_OP_CNARROW, 1, 0, 5, 0),   /* c1.mask = 0xFF & 0x0F = 0x0F  */
      b8g_insn(B8G_OP_MOVI, 6, 0, 0, 0x05u),
      b8g_insn(B8G_OP_GATE, 7, 5, 6, 0),      /* (0x0F & 0x05) == 0x05 -> 1    */
      b8g_insn(B8G_OP_CWIPE, 0, 0, 0, 0),     /* zero arena_ram & clear c0.tag */
      b8g_insn(B8G_OP_HALT, 0, 0, 0, 0),
  };
  assert(b8g_cpu_run(&cpu, prog1, 11u, 64u) == B8G_TRAP_HALTED);
  assert(cpu.r[4] == 42u && cpu.c[1].mask == 0x0Fu && cpu.r[7] == 1u);
  assert(!cpu.c[0].tag && arena_ram[8] == 0u);

  /* Dereferencing wiped (untagged) capability traps cleanly */
  cpu.trap = B8G_TRAP_NONE;
  cpu.pc = 0u;
  const uint32_t bad_tag[] = { b8g_insn(B8G_OP_CLD, 4, 0, 0, 8) };
  assert(b8g_cpu_run(&cpu, bad_tag, 1u, 4u) == B8G_TRAP_CAP_TAG);

  /* Out-of-bounds capability access traps cleanly */
  b8g_cpu_init(&cpu);
  cpu.c[0] = (b8g_hw_cap_t){ arena_ram, 16u, 0xFFu, 1u, true };
  const uint32_t bad_oob[] = { b8g_insn(B8G_OP_CLD, 4, 0, 0, 12) };
  assert(b8g_cpu_run(&cpu, bad_oob, 1u, 4u) == B8G_TRAP_CAP_BOUNDS);

  /* 2. Hardware S^3 QMUL / QCONJ exact rollback (q * q* == 1) */
  b8g_cpu_init(&cpu);
  cpu.q[0] = (b8g_hw_quat_t){ 0.5, 0.5, 0.5, 0.5 }; /* unit norm = 1 */
  const uint32_t qprog[] = {
      b8g_insn(B8G_OP_QCONJ, 1, 0, 0, 0),
      b8g_insn(B8G_OP_QMUL,  2, 0, 1, 0),
      b8g_insn(B8G_OP_HALT,  0, 0, 0, 0),
  };
  assert(b8g_cpu_run(&cpu, qprog, 3u, 16u) == B8G_TRAP_HALTED);
  assert(fabs(cpu.q[2].w - 1.0) < 1e-12 && fabs(cpu.q[2].x) < 1e-12 &&
         fabs(cpu.q[2].y) < 1e-12 && fabs(cpu.q[2].z) < 1e-12);

  /* 3. Hardware KICK instruction dispatching directly into b8g_kernel_t */
  b8g_guard_vtable_t g = {0};
  b8g_vtable_header_init(&g.header, B8G_GUARD_ABI_VERSION, (uint32_t)sizeof(g), 0u, 0u, 0u);
  g.gate = allow_gate;
  b8g_kernel_t k;
  uint32_t task = 0u, slot = 0u;
  assert(b8g_kernel_init(&k, &g) == B8G_OK);
  assert(b8g_kernel_spawn(&k, NULL, &task) == B8G_OK);
  assert(b8g_kernel_grant(&k, task, ring_add, NULL, 1u, 0u, &slot) == B8G_OK);

  b8g_task_arena_t ext = {0};
  ext.magic = B8G_ARENA_MAGIC_V3;
  ext.abi_version = B8G_ARENA_VERSION;
  b8g_ring_entry_t sq[4] = {0}, cq[4] = {0};
  b8g_ring_entry_t req = { .cap_handle = slot, .tag = { 100u, 23u } };
  assert(b8g_ring_sq_push(&ext, sq, 3u, &req));

  b8g_cpu_init(&cpu);
  b8g_cpu_attach_ring(&cpu, &k, task, &ext, sq, cq, 4u);
  const uint32_t kprog[] = {
      b8g_insn(B8G_OP_KICK, 1, 0, 0, 4),
      b8g_insn(B8G_OP_HALT, 0, 0, 0, 0),
  };
  assert(b8g_cpu_run(&cpu, kprog, 2u, 16u) == B8G_TRAP_HALTED);
  assert(cpu.r[1] == 1u);
  b8g_ring_entry_t out = {0};
  assert(b8g_ring_cq_pop(&ext, cq, 3u, &out) && out.tag[0] == 123u);

  /* 4. Control flow: loop summing 0..4 = 10 using BLT + ADD + JMP */
  b8g_cpu_init(&cpu);
  const uint32_t loop_prog[] = {
      b8g_insn(B8G_OP_MOVI, 1, 0, 0, 0),    /* 0: r1 = sum = 0            */
      b8g_insn(B8G_OP_MOVI, 2, 0, 0, 0),    /* 1: r2 = i = 0              */
      b8g_insn(B8G_OP_MOVI, 3, 0, 0, 5),    /* 2: r3 = limit = 5          */
      b8g_insn(B8G_OP_MOVI, 4, 0, 0, 1),    /* 3: r4 = step = 1           */
      b8g_insn(B8G_OP_BLT,  0, 2, 3, 6),    /* 4: if (r2 < r3) pc = 6     */
      b8g_insn(B8G_OP_JMP,  0, 0, 0, 9),    /* 5: pc = 9 (exit)           */
      b8g_insn(B8G_OP_ADD,  1, 1, 2, 0),    /* 6: r1 += r2                */
      b8g_insn(B8G_OP_ADD,  2, 2, 4, 0),    /* 7: r2 += 1                 */
      b8g_insn(B8G_OP_JMP,  0, 0, 0, 4),    /* 8: pc = 4 (loop)           */
      b8g_insn(B8G_OP_HALT, 0, 0, 0, 0),    /* 9: halt                    */
  };
  assert(b8g_cpu_run(&cpu, loop_prog, 10u, 64u) == B8G_TRAP_HALTED);
  assert(cpu.r[1] == 10u && cpu.r[2] == 5u);

  /* 5. Control flow: CALL + RET to helper subroutine, MOV, BEQ/BNE, overflow */
  b8g_cpu_init(&cpu);
  const uint32_t call_prog[] = {
      b8g_insn(B8G_OP_MOVI, 1, 0, 0, 21),   /* 0: r1 = 21                 */
      b8g_insn(B8G_OP_CALL, 0, 0, 0, 7),    /* 1: call double_r1 (pc=7)   */
      b8g_insn(B8G_OP_MOV,  2, 1, 0, 0),    /* 2: r2 = r1 (42)            */
      b8g_insn(B8G_OP_BEQ,  0, 1, 2, 5),    /* 3: r1 == r2 -> skip pc=4   */
      b8g_insn(B8G_OP_MOVI, 2, 0, 0, 99),   /* 4: skipped                 */
      b8g_insn(B8G_OP_CALL, 0, 0, 0, 7),    /* 5: call double_r1 (r1=84)  */
      b8g_insn(B8G_OP_BNE,  0, 1, 2, 9),    /* 6: 84 != 42 -> pc=9 (ret)  */
      b8g_insn(B8G_OP_ADD,  1, 1, 1, 0),    /* 7: helper: r1 = r1 + r1    */
      b8g_insn(B8G_OP_RET,  0, 0, 0, 0),    /* 8: return to caller        */
      b8g_insn(B8G_OP_RET,  0, 0, 0, 0),    /* 9: call_sp==0 -> HALTED    */
  };
  assert(b8g_cpu_run(&cpu, call_prog, 10u, 64u) == B8G_TRAP_HALTED);
  assert(cpu.r[2] == 42u && cpu.r[1] == 84u && cpu.call_sp == 0u);

  b8g_cpu_init(&cpu);
  const uint32_t overflow_prog[] = {
      b8g_insn(B8G_OP_CALL, 0, 0, 0, 0),    /* infinite recursion         */
  };
  assert(b8g_cpu_run(&cpu, overflow_prog, 1u, 64u) == B8G_TRAP_CALL_OVERFLOW);
  assert(cpu.call_sp == 32u);

  puts("b8g-cpu-test: b8g-b8g capability ISA emulator passed.");
  return 0;
}
