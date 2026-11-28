// SPDX-License-Identifier: BSD-3-Clause
//
// compiler/adapters/arm64-adapter.mts - Self-hosted StealifyLang b8g-b8g -> AArch64 (ARM64)
// 1-to-1 hardware instruction adapter.
//
// Maps b8g-b8g architectural registers r0..r15 1-to-1 onto physical AArch64
// 64-bit registers x0..x15. All exports are standalone leaf functions so
// holo-build emits independent `application/vnd.b8g.fn.v1` CAS blobs that
// execute directly on the Tier-1 x86_64 W^X JIT.

import type { u32 } from '../../interface/stealify-lang/types.mts';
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
  B8G_OP_RET,
} from '../../interface/stealify-lang/constants.mts';

// Encode a 64-bit AArch64 data-processing (register) instruction:
// [31:21/10 baseOp][20:16 Rm][15:10 baseOp][9:5 Rn][4:0 Rd]
export function arm64EncodeDpReg(
  baseOp: u32,
  rm: u32,
  rn: u32,
  rd: u32,
): u32 {
  return baseOp | ((rm & 0x1F) << 16) | ((rn & 0x1F) << 5) | (rd & 0x1F);
}

// Encode a 64-bit AArch64 MOVZ Xd, #imm14 (LSL #0):
// [31:21 0x694][20:5 imm16 (zero-extended imm14)][4:0 Rd]
export function arm64EncodeMovz(imm14: u32, rd: u32): u32 {
  return 0xD2800000 | ((imm14 & 0x3FFF) << 5) | (rd & 0x1F);
}

// Translate a single 32-bit b8g-b8g instruction word into a 32-bit AArch64 machine word.
// Self-contained leaf function so holo-build emits a standalone `application/vnd.b8g.fn.v1`
// CAS blob that executes directly on the Tier-1 x86_64 W^X JIT.
export function b8gToArm64(insn: u32): u32 {
  let op: u32 = (insn >> 26) & 0x3F;
  let rd: u32 = (insn >> 22) & 0x0F;
  let ra: u32 = (insn >> 18) & 0x0F;
  let rb: u32 = (insn >> 14) & 0x0F;
  let imm14: u32 = insn & 0x3FFF;

  // B8G_OP_HALT / B8G_OP_RET -> RET (x30 = 0xD65F03C0)
  if (op === B8G_OP_HALT || op === B8G_OP_RET) {
    return 0xD65F03C0;
  }

  // B8G_OP_MOVI -> MOVZ Xd, #imm14
  if (op === B8G_OP_MOVI) {
    return 0xD2800000 | (imm14 << 5) | rd;
  }

  // B8G_OP_MOV -> ORR Xd, XZR(31), Xa
  if (op === B8G_OP_MOV) {
    return 0xAA0003E0 | (ra << 16) | rd;
  }

  // B8G_OP_ADD -> ADD Xd, Xa, Xb
  if (op === B8G_OP_ADD) {
    return 0x8B000000 | (rb << 16) | (ra << 5) | rd;
  }

  // B8G_OP_SUB -> SUB Xd, Xa, Xb
  if (op === B8G_OP_SUB) {
    return 0xCB000000 | (rb << 16) | (ra << 5) | rd;
  }

  // B8G_OP_MUL -> MUL Xd, Xa, Xb (MADD Xd, Xa, Xb, XZR)
  if (op === B8G_OP_MUL) {
    return 0x9B007C00 | (rb << 16) | (ra << 5) | rd;
  }

  // B8G_OP_AND -> AND Xd, Xa, Xb
  if (op === B8G_OP_AND) {
    return 0x8A000000 | (rb << 16) | (ra << 5) | rd;
  }

  // B8G_OP_OR -> ORR Xd, Xa, Xb
  if (op === B8G_OP_OR) {
    return 0xAA000000 | (rb << 16) | (ra << 5) | rd;
  }

  // B8G_OP_XOR -> EOR Xd, Xa, Xb
  if (op === B8G_OP_XOR) {
    return 0xCA000000 | (rb << 16) | (ra << 5) | rd;
  }

  // B8G_OP_SHL -> LSLV Xd, Xa, Xb
  if (op === B8G_OP_SHL) {
    return 0x9AC02000 | (rb << 16) | (ra << 5) | rd;
  }

  // B8G_OP_SHR -> LSRV Xd, Xa, Xb
  if (op === B8G_OP_SHR) {
    return 0x9AC02400 | (rb << 16) | (ra << 5) | rd;
  }

  // Fallback: AArch64 NOP (0xD503201F)
  return 0xD503201F;
}
