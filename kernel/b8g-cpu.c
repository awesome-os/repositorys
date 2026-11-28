/* SPDX-License-Identifier: BSD-3-Clause */
/*
 * b8g-cpu.c - Freestanding C11 golden reference emulator for `--target=b8g-b8g`.
 *
 * Zero stdlib, zero heap allocation. Serves both as the software reference
 * today and as the lockstep golden model for future FPGA/RTL cosimulation.
 */
#include "b8g-isa.h"

static void cpu_zero(void *dst, size_t n) {
  volatile uint8_t *p = (volatile uint8_t *)dst;
  for (size_t i = 0u; i < n; ++i) p[i] = 0u;
}

static uint64_t load_u64_le(const uint8_t *p) {
  return ((uint64_t)p[0])       | ((uint64_t)p[1] << 8)  |
         ((uint64_t)p[2] << 16) | ((uint64_t)p[3] << 24) |
         ((uint64_t)p[4] << 32) | ((uint64_t)p[5] << 40) |
         ((uint64_t)p[6] << 48) | ((uint64_t)p[7] << 56);
}

static void store_u64_le(uint8_t *p, uint64_t v) {
  p[0] = (uint8_t)(v);       p[1] = (uint8_t)(v >> 8);
  p[2] = (uint8_t)(v >> 16); p[3] = (uint8_t)(v >> 24);
  p[4] = (uint8_t)(v >> 32); p[5] = (uint8_t)(v >> 40);
  p[6] = (uint8_t)(v >> 48); p[7] = (uint8_t)(v >> 56);
}

void b8g_cpu_init(b8g_cpu_t *cpu) {
  cpu_zero(cpu, sizeof(*cpu));
  for (uint32_t i = 0u; i < 4u; ++i) cpu->q[i].w = 1.0;
}

void b8g_cpu_attach_ring(b8g_cpu_t *cpu, b8g_kernel_t *k, uint32_t task_id,
                         b8g_task_arena_t *ext_arena, const b8g_ring_entry_t *sq,
                         b8g_ring_entry_t *cq, uint32_t ring_cap) {
  cpu->kernel = k;
  cpu->task_id = task_id;
  cpu->ext_arena = ext_arena;
  cpu->sq = sq;
  cpu->cq = cq;
  cpu->ring_cap = ring_cap;
}

b8g_cpu_trap_t b8g_cpu_step(b8g_cpu_t *cpu, const uint32_t *code, uint32_t code_len) {
  if (cpu->trap != B8G_TRAP_NONE) return cpu->trap;
  if (cpu->pc >= code_len) { cpu->trap = B8G_TRAP_HALTED; return cpu->trap; }

  uint32_t insn = code[cpu->pc++];
  uint32_t op = (insn >> 26) & 0x3Fu;
  uint32_t rd = (insn >> 22) & 0xFu;
  uint32_t ra = (insn >> 18) & 0xFu;
  uint32_t rb = (insn >> 14) & 0xFu;
  uint32_t imm = insn & 0x3FFFu;

  switch (op) {
    case B8G_OP_HALT:
      cpu->trap = B8G_TRAP_HALTED;
      break;
    case B8G_OP_MOVI: cpu->r[rd] = imm; break;
    case B8G_OP_ADD:  cpu->r[rd] = cpu->r[ra] + cpu->r[rb]; break;
    case B8G_OP_SUB:  cpu->r[rd] = cpu->r[ra] - cpu->r[rb]; break;
    case B8G_OP_MUL:  cpu->r[rd] = cpu->r[ra] * cpu->r[rb]; break;
    case B8G_OP_AND:  cpu->r[rd] = cpu->r[ra] & cpu->r[rb]; break;
    case B8G_OP_OR:   cpu->r[rd] = cpu->r[ra] | cpu->r[rb]; break;
    case B8G_OP_XOR:  cpu->r[rd] = cpu->r[ra] ^ cpu->r[rb]; break;
    case B8G_OP_MOV:  cpu->r[rd] = cpu->r[ra]; break;
    case B8G_OP_SHL:  cpu->r[rd] = cpu->r[ra] << (cpu->r[rb] & 63u); break;
    case B8G_OP_SHR:  cpu->r[rd] = cpu->r[ra] >> (cpu->r[rb] & 63u); break;

    case B8G_OP_CLD:
    case B8G_OP_CST: {
      if (ra >= 8u || !cpu->c[ra].tag || cpu->c[ra].base == NULL) {
        cpu->trap = B8G_TRAP_CAP_TAG;
        break;
      }
      uint64_t off = cpu->r[rb] + imm;
      if (off > cpu->c[ra].len || (cpu->c[ra].len - off) < 8u) {
        cpu->trap = B8G_TRAP_CAP_BOUNDS;
        break;
      }
      if (op == B8G_OP_CLD) cpu->r[rd] = load_u64_le(cpu->c[ra].base + off);
      else store_u64_le(cpu->c[ra].base + off, cpu->r[rd]);
      break;
    }

    case B8G_OP_CNARROW: {
      if (rd >= 8u || ra >= 8u) { cpu->trap = B8G_TRAP_CAP_TAG; break; }
      b8g_hw_cap_t src = cpu->c[ra];
      if (!src.tag) { cpu->c[rd].tag = false; cpu->trap = B8G_TRAP_CAP_TAG; break; }
      src.mask &= cpu->r[rb];
      cpu->c[rd] = src;
      break;
    }

    case B8G_OP_CWIPE: {
      if (ra >= 8u || !cpu->c[ra].tag || cpu->c[ra].base == NULL) {
        cpu->trap = B8G_TRAP_CAP_TAG;
        break;
      }
      cpu_zero(cpu->c[ra].base, cpu->c[ra].len);
      cpu->c[ra].tag = false;
      cpu->c[ra].base = NULL;
      cpu->c[ra].len = 0u;
      cpu->c[ra].gen += 1u;
      break;
    }

    case B8G_OP_GATE: {
      uint64_t tok = cpu->r[ra], req = cpu->r[rb];
      cpu->r[rd] = (((tok & req) ^ req) == 0u) ? 1u : 0u;
      break;
    }

    case B8G_OP_KICK: {
      if (cpu->kernel == NULL || cpu->ext_arena == NULL) {
        cpu->trap = B8G_TRAP_NO_RING;
        break;
      }
      uint32_t done = 0u;
      (void)b8g_kernel_kick_ring(cpu->kernel, cpu->task_id, cpu->ext_arena,
                                 cpu->sq, cpu->cq, cpu->ring_cap, imm, &done);
      cpu->r[rd] = done;
      break;
    }

    case B8G_OP_JMP:
      cpu->pc = imm;
      break;
    case B8G_OP_BEQ:
      if (cpu->r[ra] == cpu->r[rb]) cpu->pc = imm;
      break;
    case B8G_OP_BNE:
      if (cpu->r[ra] != cpu->r[rb]) cpu->pc = imm;
      break;
    case B8G_OP_BLT:
      if (cpu->r[ra] < cpu->r[rb]) cpu->pc = imm;
      break;
    case B8G_OP_CALL:
      if (cpu->call_sp >= 32u) {
        cpu->trap = B8G_TRAP_CALL_OVERFLOW;
        break;
      }
      cpu->call_stack[cpu->call_sp++] = cpu->pc;
      cpu->pc = imm;
      break;
    case B8G_OP_RET:
      if (cpu->call_sp == 0u) {
        cpu->trap = B8G_TRAP_HALTED;
        break;
      }
      cpu->pc = cpu->call_stack[--cpu->call_sp];
      break;

    case B8G_OP_QMUL: {
      if (rd >= 4u || ra >= 4u || rb >= 4u) { cpu->trap = B8G_TRAP_BAD_OP; break; }
      b8g_hw_quat_t a = cpu->q[ra], b = cpu->q[rb];
      cpu->q[rd].w = a.w * b.w - a.x * b.x - a.y * b.y - a.z * b.z;
      cpu->q[rd].x = a.w * b.x + a.x * b.w + a.y * b.z - a.z * b.y;
      cpu->q[rd].y = a.w * b.y - a.x * b.z + a.y * b.w + a.z * b.x;
      cpu->q[rd].z = a.w * b.z + a.x * b.y - a.y * b.x + a.z * b.w;
      break;
    }

    case B8G_OP_QCONJ: {
      if (rd >= 4u || ra >= 4u) { cpu->trap = B8G_TRAP_BAD_OP; break; }
      b8g_hw_quat_t a = cpu->q[ra];
      cpu->q[rd].w =  a.w;
      cpu->q[rd].x = -a.x;
      cpu->q[rd].y = -a.y;
      cpu->q[rd].z = -a.z;
      break;
    }

    default:
      cpu->trap = B8G_TRAP_BAD_OP;
      break;
  }
  return cpu->trap;
}

b8g_cpu_trap_t b8g_cpu_run(b8g_cpu_t *cpu, const uint32_t *code, uint32_t code_len,
                           uint32_t max_steps) {
  for (uint32_t s = 0u; s < max_steps && cpu->trap == B8G_TRAP_NONE; ++s) {
    (void)b8g_cpu_step(cpu, code, code_len);
  }
  return cpu->trap;
}
