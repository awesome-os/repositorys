/* SPDX-License-Identifier: BSD-3-Clause */
/*
 * src/b8g-jit-x64.h - Tier-1 W^X 1-Pass `b8g-b8g` -> x86_64 Template JIT.
 *
 * Translates any pure ALU / branch / 1-cycle GATE `application/vnd.b8g.fn.v1`
 * blob directly into native x86_64 machine code at load time — ZERO LLVM,
 * ZERO external assembler, W^X (`PAGE_READWRITE` -> `PAGE_EXECUTE_READ`).
 *
 * Calling convention: `uint64_t fn(uint64_t *regs)` where `regs = cpu->r[0..15]`.
 */
#ifndef HOLO_COMPILER_SRC_B8G_JIT_X64_H
#define HOLO_COMPILER_SRC_B8G_JIT_X64_H

#include <stdbool.h>
#include <stdint.h>
#include <string.h>

#include "b8g-isa.h"

#if defined(_WIN32)
#define WIN32_LEAN_AND_MEAN
#include <windows.h>
#else
#include <sys/mman.h>
#endif

#if defined(__x86_64__) || defined(_M_X64)
#define B8G_JIT_X64_SUPPORTED 1
#else
#define B8G_JIT_X64_SUPPORTED 0
#endif

typedef uint64_t (*b8g_jit_fn_t)(uint64_t *regs);

typedef struct {
  uint8_t *buf;
  size_t len;
  size_t cap;
} b8g_x64_emit_t;

static void jit_u8(b8g_x64_emit_t *e, uint8_t b) {
  if (e->len < e->cap) e->buf[e->len++] = b;
}

static void jit_u32(b8g_x64_emit_t *e, uint32_t v) {
  jit_u8(e, (uint8_t)(v & 0xFFu));
  jit_u8(e, (uint8_t)((v >> 8) & 0xFFu));
  jit_u8(e, (uint8_t)((v >> 16) & 0xFFu));
  jit_u8(e, (uint8_t)((v >> 24) & 0xFFu));
}

/* mov rax, [r8 + reg*8] */
static void jit_load_rax(b8g_x64_emit_t *e, uint32_t reg) {
  jit_u8(e, 0x49u); jit_u8(e, 0x8Bu); jit_u8(e, 0x40u);
  jit_u8(e, (uint8_t)((reg & 0xFu) * 8u));
}

/* mov rdx, [r8 + reg*8] */
static void jit_load_rdx(b8g_x64_emit_t *e, uint32_t reg) {
  jit_u8(e, 0x49u); jit_u8(e, 0x8Bu); jit_u8(e, 0x50u);
  jit_u8(e, (uint8_t)((reg & 0xFu) * 8u));
}

/* mov rcx, [r8 + reg*8] */
static void jit_load_rcx(b8g_x64_emit_t *e, uint32_t reg) {
  jit_u8(e, 0x49u); jit_u8(e, 0x8Bu); jit_u8(e, 0x48u);
  jit_u8(e, (uint8_t)((reg & 0xFu) * 8u));
}

/* mov [r8 + reg*8], rax */
static void jit_store_rax(b8g_x64_emit_t *e, uint32_t reg) {
  jit_u8(e, 0x49u); jit_u8(e, 0x89u); jit_u8(e, 0x40u);
  jit_u8(e, (uint8_t)((reg & 0xFu) * 8u));
}

/* <op> rax, [r8 + reg*8] */
static void jit_alu_mem(b8g_x64_emit_t *e, uint8_t opcode, uint32_t reg) {
  jit_u8(e, 0x49u); jit_u8(e, opcode); jit_u8(e, 0x40u);
  jit_u8(e, (uint8_t)((reg & 0xFu) * 8u));
}

static bool b8g_jit_x64_can_compile(const uint32_t *code, uint32_t count) {
#if !B8G_JIT_X64_SUPPORTED
  (void)code; (void)count;
  return false;
#else
  if (!code || count == 0u || count > 512u) return false;
  for (uint32_t i = 0; i < count; ++i) {
    uint32_t op = (code[i] >> 26) & 0x3Fu;
    switch (op) {
      case B8G_OP_HALT:
      case B8G_OP_MOVI:
      case B8G_OP_MOV:
      case B8G_OP_ADD:
      case B8G_OP_SUB:
      case B8G_OP_MUL:
      case B8G_OP_AND:
      case B8G_OP_OR:
      case B8G_OP_XOR:
      case B8G_OP_SHL:
      case B8G_OP_SHR:
      case B8G_OP_GATE:
      case B8G_OP_JMP:
      case B8G_OP_BEQ:
      case B8G_OP_BNE:
      case B8G_OP_BLT:
      case B8G_OP_RET:
        break;
      default:
        return false;
    }
  }
  return true;
#endif
}

typedef struct {
  size_t patch_off;
  uint32_t target_pc;
} b8g_jit_fixup_t;

static bool b8g_jit_x64_run(const uint32_t *code, uint32_t count,
                            uint64_t regs[16], uint64_t *out_result) {
#if !B8G_JIT_X64_SUPPORTED
  (void)code; (void)count; (void)regs; (void)out_result;
  return false;
#else
  if (!b8g_jit_x64_can_compile(code, count)) return false;

  const size_t page_sz = 16384u;
#if defined(_WIN32)
  uint8_t *mem = (uint8_t *)VirtualAlloc(NULL, page_sz,
                                         MEM_COMMIT | MEM_RESERVE,
                                         PAGE_READWRITE);
  if (!mem) return false;
#else
  uint8_t *mem = (uint8_t *)mmap(NULL, page_sz, PROT_READ | PROT_WRITE,
                                 MAP_PRIVATE | MAP_ANONYMOUS, -1, 0);
  if (mem == MAP_FAILED) return false;
#endif

  b8g_x64_emit_t e = { mem, 0u, page_sz };
  size_t insn_off[513];
  b8g_jit_fixup_t fixups[256];
  uint32_t fixup_count = 0;

  /* Prologue: move regs pointer into r8 (Win64: rcx, SysV: rdi) */
#if defined(_WIN32)
  jit_u8(&e, 0x49u); jit_u8(&e, 0x89u); jit_u8(&e, 0xC8u); /* mov r8, rcx */
#else
  jit_u8(&e, 0x49u); jit_u8(&e, 0x89u); jit_u8(&e, 0xF8u); /* mov r8, rdi */
#endif

  for (uint32_t pc = 0; pc < count; ++pc) {
    insn_off[pc] = e.len;
    uint32_t w = code[pc];
    uint32_t op    = (w >> 26) & 0x3Fu;
    uint32_t rd    = (w >> 22) & 0xFu;
    uint32_t ra    = (w >> 18) & 0xFu;
    uint32_t rb    = (w >> 14) & 0xFu;
    uint32_t imm14 = w & 0x3FFFu;

    switch (op) {
      case B8G_OP_HALT:
      case B8G_OP_RET:
        jit_load_rax(&e, 0u);
        jit_u8(&e, 0xC3u); /* ret */
        break;
      case B8G_OP_MOVI:
        jit_u8(&e, 0xB8u); jit_u32(&e, imm14); /* mov eax, imm14 (zero-extends to rax) */
        jit_store_rax(&e, rd);
        break;
      case B8G_OP_MOV:
        jit_load_rax(&e, ra);
        jit_store_rax(&e, rd);
        break;
      case B8G_OP_ADD:
        jit_load_rax(&e, ra);
        jit_alu_mem(&e, 0x03u, rb); /* add rax, [r8 + rb*8] */
        jit_store_rax(&e, rd);
        break;
      case B8G_OP_SUB:
        jit_load_rax(&e, ra);
        jit_alu_mem(&e, 0x2Bu, rb); /* sub rax, [r8 + rb*8] */
        jit_store_rax(&e, rd);
        break;
      case B8G_OP_MUL:
        jit_load_rax(&e, ra);
        jit_u8(&e, 0x49u); jit_u8(&e, 0x0Fu); jit_u8(&e, 0xAFu);
        jit_u8(&e, 0x40u); jit_u8(&e, (uint8_t)(rb * 8u)); /* imul rax, [r8 + rb*8] */
        jit_store_rax(&e, rd);
        break;
      case B8G_OP_AND:
        jit_load_rax(&e, ra);
        jit_alu_mem(&e, 0x23u, rb); /* and rax, [r8 + rb*8] */
        jit_store_rax(&e, rd);
        break;
      case B8G_OP_OR:
        jit_load_rax(&e, ra);
        jit_alu_mem(&e, 0x0Bu, rb); /* or rax, [r8 + rb*8] */
        jit_store_rax(&e, rd);
        break;
      case B8G_OP_XOR:
        jit_load_rax(&e, ra);
        jit_alu_mem(&e, 0x33u, rb); /* xor rax, [r8 + rb*8] */
        jit_store_rax(&e, rd);
        break;
      case B8G_OP_SHL:
        jit_load_rax(&e, ra);
        jit_load_rcx(&e, rb);
        jit_u8(&e, 0x48u); jit_u8(&e, 0xD3u); jit_u8(&e, 0xE0u); /* shl rax, cl */
        jit_store_rax(&e, rd);
        break;
      case B8G_OP_SHR:
        jit_load_rax(&e, ra);
        jit_load_rcx(&e, rb);
        jit_u8(&e, 0x48u); jit_u8(&e, 0xD3u); jit_u8(&e, 0xE8u); /* shr rax, cl */
        jit_store_rax(&e, rd);
        break;
      case B8G_OP_GATE:
        jit_load_rax(&e, ra);
        jit_load_rdx(&e, rb);
        jit_u8(&e, 0x48u); jit_u8(&e, 0x21u); jit_u8(&e, 0xD0u); /* and rax, rdx */
        jit_u8(&e, 0x48u); jit_u8(&e, 0x31u); jit_u8(&e, 0xD0u); /* xor rax, rdx */
        jit_u8(&e, 0x48u); jit_u8(&e, 0x85u); jit_u8(&e, 0xC0u); /* test rax, rax */
        jit_u8(&e, 0x0Fu); jit_u8(&e, 0x94u); jit_u8(&e, 0xC0u); /* sete al */
        jit_u8(&e, 0x0Fu); jit_u8(&e, 0xB6u); jit_u8(&e, 0xC0u); /* movzx eax, al */
        jit_store_rax(&e, rd);
        break;
      case B8G_OP_JMP:
        jit_u8(&e, 0xE9u); /* jmp rel32 */
        if (fixup_count < 256u) {
          fixups[fixup_count].patch_off = e.len;
          fixups[fixup_count].target_pc = imm14;
          fixup_count++;
        }
        jit_u32(&e, 0u);
        break;
      case B8G_OP_BEQ:
      case B8G_OP_BNE:
      case B8G_OP_BLT:
        jit_load_rax(&e, ra);
        jit_alu_mem(&e, 0x3Bu, rb); /* cmp rax, [r8 + rb*8] */
        jit_u8(&e, 0x0Fu);
        jit_u8(&e, (op == B8G_OP_BEQ) ? 0x84u : (op == B8G_OP_BNE ? 0x85u : 0x82u));
        if (fixup_count < 256u) {
          fixups[fixup_count].patch_off = e.len;
          fixups[fixup_count].target_pc = imm14;
          fixup_count++;
        }
        jit_u32(&e, 0u);
        break;
      default:
        break;
    }
  }
  insn_off[count] = e.len;
  jit_load_rax(&e, 0u);
  jit_u8(&e, 0xC3u); /* fallback epilogue ret */

  /* Patch all relative branch displacements */
  for (uint32_t i = 0; i < fixup_count; ++i) {
    uint32_t tpc = fixups[i].target_pc;
    if (tpc > count) tpc = count;
    int32_t rel = (int32_t)insn_off[tpc] - (int32_t)(fixups[i].patch_off + 4u);
    memcpy(mem + fixups[i].patch_off, &rel, sizeof(rel));
  }

  /* W^X flip: RW -> RX */
#if defined(_WIN32)
  DWORD old_prot = 0;
  if (!VirtualProtect(mem, page_sz, PAGE_EXECUTE_READ, &old_prot)) {
    VirtualFree(mem, 0u, MEM_RELEASE);
    return false;
  }
#else
  if (mprotect(mem, page_sz, PROT_READ | PROT_EXEC) != 0) {
    munmap(mem, page_sz);
    return false;
  }
#endif

  b8g_jit_fn_t fn = NULL;
  memcpy(&fn, &mem, sizeof(fn));
  uint64_t res = fn(regs);
  if (out_result) *out_result = res;

#if defined(_WIN32)
  VirtualFree(mem, 0u, MEM_RELEASE);
#else
  munmap(mem, page_sz);
#endif
  return true;
#endif
}

#endif /* HOLO_COMPILER_SRC_B8G_JIT_X64_H */
