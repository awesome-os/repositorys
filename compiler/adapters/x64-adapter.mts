// SPDX-License-Identifier: BSD-3-Clause
//
// compiler/adapters/x64-adapter.mts - Self-hosted StealifyLang b8g-b8g -> x86_64
// Tier-1 W^X template JIT instruction encoder matching `src/b8g-jit-x64.h` byte-for-byte.
//
// All instruction sequences are packed little-endian into 32-bit `u32` words so
// JS/Node dev execution and `b8g-b8g` Tier-1 JIT execution match 100%.

import type { u32, u64 } from '../../interface/stealify-lang/types.mts';
import {
  B8G_OP_HALT,
  B8G_OP_MOVI,
  B8G_OP_ADD,
  B8G_OP_SUB,
  B8G_OP_MUL,
  B8G_OP_AND,
  B8G_OP_OR,
  B8G_OP_XOR,
  B8G_OP_MOV,
  B8G_OP_SHL,
  B8G_OP_SHR,
  B8G_OP_GATE,
  B8G_OP_JMP,
  B8G_OP_BEQ,
  B8G_OP_BNE,
  B8G_OP_BLT,
  B8G_OP_RET,
} from '../../interface/stealify-lang/constants.mts';

// Encode 4-byte `mov rax, [r8 + reg*8]`: 49 8B 40 <reg*8> (packed LE).
export function x64LoadRax(reg: u32): u32 {
  let disp: u32 = ((reg & 0x0F) * 8) << 24;
  return (0x49 | (0x8B << 8) | (0x40 << 16)) | disp;
}

// Encode 4-byte `mov [r8 + reg*8], rax`: 49 89 40 <reg*8> (packed LE).
export function x64StoreRax(reg: u32): u32 {
  let disp: u32 = ((reg & 0x0F) * 8) << 24;
  return (0x49 | (0x89 << 8) | (0x40 << 16)) | disp;
}

// Encode 4-byte `mov rcx, [r8 + reg*8]`: 49 8B 48 <reg*8> (packed LE).
export function x64LoadRcx(reg: u32): u32 {
  let disp: u32 = ((reg & 0x0F) * 8) << 24;
  return (0x49 | (0x8B << 8) | (0x48 << 16)) | disp;
}

// Encode 4-byte `<op> rax, [r8 + reg*8]`: 49 <opcode> 40 <reg*8> (packed LE).
// Returns 4x NOP (`0x90909090`) if `op` is not a direct memory-operand ALU op.
export function x64AluMem(op: u32, reg: u32): u32 {
  let disp: u32 = ((reg & 0x0F) * 8) << 24;
  if (op === B8G_OP_ADD) {
    return (0x49 | (0x03 << 8) | (0x40 << 16)) | disp;
  }
  if (op === B8G_OP_SUB) {
    return (0x49 | (0x2B << 8) | (0x40 << 16)) | disp;
  }
  if (op === B8G_OP_AND) {
    return (0x49 | (0x23 << 8) | (0x40 << 16)) | disp;
  }
  if (op === B8G_OP_OR) {
    return (0x49 | (0x0B << 8) | (0x40 << 16)) | disp;
  }
  if (op === B8G_OP_XOR) {
    return (0x49 | (0x33 << 8) | (0x40 << 16)) | disp;
  }
  return 0x90909090;
}

// Encode 3-byte `shl rax, cl` (48 D3 E0) or `shr rax, cl` (48 D3 E8) (packed LE).
// Returns 1-byte NOP (`0x90`) if `op` is not a shift op.
export function x64ShiftRaxCl(op: u32): u32 {
  if (op === B8G_OP_SHL) {
    return 0x48 | (0xD3 << 8) | (0xE0 << 16);
  }
  if (op === B8G_OP_SHR) {
    return 0x48 | (0xD3 << 8) | (0xE8 << 16);
  }
  return 0x90;
}

// Return 1 if `op` is supported by the Tier-1 x86_64 W^X JIT (`b8g-jit-x64.h`), else 0.
export function x64CanJitOp(op: u32): u32 {
  if (
    op === B8G_OP_HALT ||
    op === B8G_OP_MOVI ||
    op === B8G_OP_MOV ||
    op === B8G_OP_ADD ||
    op === B8G_OP_SUB ||
    op === B8G_OP_MUL
  ) {
    return 1;
  }
  if (
    op === B8G_OP_AND ||
    op === B8G_OP_OR ||
    op === B8G_OP_XOR ||
    op === B8G_OP_SHL ||
    op === B8G_OP_SHR ||
    op === B8G_OP_GATE
  ) {
    return 1;
  }
  if (
    op === B8G_OP_JMP ||
    op === B8G_OP_BEQ ||
    op === B8G_OP_BNE ||
    op === B8G_OP_BLT ||
    op === B8G_OP_RET
  ) {
    return 1;
  }
  return 0;
}
