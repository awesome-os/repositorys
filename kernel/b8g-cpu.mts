/* SPDX-License-Identifier: BSD-3-Clause */
/**
 * kernel/b8g-cpu.mts
 *
 * Canonical, zero-@ StealifyLang specification of the B8G-ISA 32-bit
 * instruction codec, ALU execution core (including 1-cycle hardware GATE),
 * capability bounds check, and branch predicate unit.
 *
 * Mirrors `kernel/b8g-cpu.c` and `kernel/b8g-isa.h`. Runs directly in JS/TS
 * and compiles via `holo-build --target=b8g-b8g` into function-granular
 * `application/vnd.b8g.fn.v1` OCI 1.1 CAS blobs on the Tier-1 x86_64 JIT.
 */
import type { u32, u64 } from '../interface/stealify-lang/types.mts';
import {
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
} from '../interface/stealify-lang/constants.mts';

/** Exact 32-bit bit-packing: [31:26 op][25:22 rd][21:18 ra][17:14 rb][13:0 imm14]. */
export function b8gEncodeInsn(
  op: u32,
  rd: u32,
  ra: u32,
  rb: u32,
  imm14: u32,
): u32 {
  return ((op & 0x3F) << 26) | ((rd & 0x0F) << 22) | ((ra & 0x0F) << 18) | ((rb & 0x0F) << 14) | (imm14 & 0x3FFF);
}

/** Decode 6-bit opcode field [31:26]. */
export function b8gDecodeOp(insn: u32): u32 {
  return (insn >> 26) & 0x3F;
}

/** Decode 4-bit destination register field [25:22]. */
export function b8gDecodeRd(insn: u32): u32 {
  return (insn >> 22) & 0x0F;
}

/** Decode 4-bit source register A field [21:18]. */
export function b8gDecodeRa(insn: u32): u32 {
  return (insn >> 18) & 0x0F;
}

/** Decode 4-bit source register B field [17:14]. */
export function b8gDecodeRb(insn: u32): u32 {
  return (insn >> 14) & 0x0F;
}

/** Decode 14-bit immediate field [13:0]. */
export function b8gDecodeImm14(insn: u32): u32 {
  return insn & 0x3FFF;
}

/**
 * Execute B8G-ISA ALU and 1-cycle capability GATE operations.
 * Returns 0 for non-ALU opcodes.
 */
export function b8gAluExec(op: u32, a: u64, b: u64): u64 {
  if (op === B8G_OP_ADD) {
    return a + b;
  }
  if (op === B8G_OP_SUB) {
    return a - b;
  }
  if (op === B8G_OP_MUL) {
    return a * b;
  }
  if (op === B8G_OP_AND) {
    return a & b;
  }
  if (op === B8G_OP_OR) {
    return a | b;
  }
  if (op === B8G_OP_XOR) {
    return a ^ b;
  }
  if (op === B8G_OP_MOV) {
    return a;
  }
  if (op === B8G_OP_SHL) {
    return a << (b & 63);
  }
  if (op === B8G_OP_SHR) {
    return a >> (b & 63);
  }
  if (op === B8G_OP_GATE) {
    if (((a & b) ^ b) === 0) {
      return 1;
    }
    return 0;
  }
  return 0;
}

/** Overflow-safe capability bounds check: returns 1 if [off, off+width) fits in [0, capLen). */
export function b8gCapBoundsOk(capLen: u64, off: u64, width: u64): u32 {
  if (off <= capLen && (capLen - off) >= width) {
    return 1;
  }
  return 0;
}

/** Branch predicate evaluator for JMP, BEQ, BNE, BLT. */
export function b8gBranchTaken(op: u32, a: u64, b: u64): u32 {
  if (op === B8G_OP_JMP) {
    return 1;
  }
  if (op === B8G_OP_BEQ && a === b) {
    return 1;
  }
  if (op === B8G_OP_BNE && a !== b) {
    return 1;
  }
  if (op === B8G_OP_BLT && a < b) {
    return 1;
  }
  return 0;
}
