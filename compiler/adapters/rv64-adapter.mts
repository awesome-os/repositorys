// SPDX-License-Identifier: BSD-3-Clause
//
// compiler/adapters/rv64-adapter.mts - Self-hosted StealifyLang b8g-b8g -> RV64IM + custom-0
// 1-to-1 hardware instruction adapter.
//
// Imports all ISA & RV64 opcodes from the central `constants.mts` registry.
// Constant shifts/masks like `(0x20 << 25) | RV64_OP_REG` are pre-computed at
// compile time by the StealifyLang AST constant folder and tree-shaken per function.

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
  B8G_OP_CWIPE,
  B8G_OP_GATE,
  B8G_OP_KICK,
  B8G_OP_RET,
  RV64_OP_REG,
  RV64_OP_IMM,
  RV64_OP_JALR,
  RV64_OP_CUSTOM0,
  RV64_REG_BASE,
} from '../../interface/stealify-lang/constants.mts';

// Encode a standard RISC-V 32-bit R-type instruction:
// [31:25 funct7][24:20 rs2][19:15 rs1][14:12 funct3][11:7 rd][6:0 opcode]
export function rv64EncodeR(
  funct7: u32,
  rs2: u32,
  rs1: u32,
  funct3: u32,
  rd: u32,
  opcode: u32,
): u32 {
  return (
    ((funct7 & 0x7F) << 25) |
    ((rs2 & 0x1F) << 20) |
    ((rs1 & 0x1F) << 15) |
    ((funct3 & 0x07) << 12) |
    ((rd & 0x1F) << 7) |
    (opcode & 0x7F)
  );
}

// Encode a standard RISC-V 32-bit I-type instruction:
// [31:20 imm12][19:15 rs1][14:12 funct3][11:7 rd][6:0 opcode]
export function rv64EncodeI(
  imm12: u32,
  rs1: u32,
  funct3: u32,
  rd: u32,
  opcode: u32,
): u32 {
  return (
    ((imm12 & 0xFFF) << 20) |
    ((rs1 & 0x1F) << 15) |
    ((funct3 & 0x07) << 12) |
    ((rd & 0x1F) << 7) |
    (opcode & 0x7F)
  );
}

// Translate a single 32-bit b8g-b8g instruction word into a 32-bit RV64IM / custom-0 word.
// Self-contained leaf function so holo-build emits a standalone `application/vnd.b8g.fn.v1`
// CAS blob that executes directly on the Tier-1 x86_64 W^X JIT.
export function b8gToRv64(insn: u32): u32 {
  let op: u32 = (insn >> 26) & 0x3F;
  let rd: u32 = ((insn >> 22) & 0x0F) + RV64_REG_BASE;
  let ra: u32 = ((insn >> 18) & 0x0F) + RV64_REG_BASE;
  let rb: u32 = ((insn >> 14) & 0x0F) + RV64_REG_BASE;
  let imm: u32 = insn & 0xFFF;

  // B8G_OP_HALT / B8G_OP_RET -> jalr x0, x1, 0 (RET = 0x00008067, compile-time folded)
  if (op === B8G_OP_HALT || op === B8G_OP_RET) {
    return (1 << 15) | RV64_OP_JALR;
  }

  // B8G_OP_MOVI -> addi rd, x0, imm12
  if (op === B8G_OP_MOVI) {
    return (imm << 20) | (rd << 7) | RV64_OP_IMM;
  }

  // B8G_OP_MOV -> addi rd, ra, 0
  if (op === B8G_OP_MOV) {
    return (ra << 15) | (rd << 7) | RV64_OP_IMM;
  }

  // B8G_OP_ADD -> add rd, ra, rb
  if (op === B8G_OP_ADD) {
    return (rb << 20) | (ra << 15) | (rd << 7) | RV64_OP_REG;
  }

  // B8G_OP_SUB -> sub rd, ra, rb (0x20 << 25 pre-computed at compile time!)
  if (op === B8G_OP_SUB) {
    return (rb << 20) | (ra << 15) | (rd << 7) | ((0x20 << 25) | RV64_OP_REG);
  }

  // B8G_OP_MUL -> mul rd, ra, rb (RV64M: 0x01 << 25 pre-computed at compile time!)
  if (op === B8G_OP_MUL) {
    return (rb << 20) | (ra << 15) | (rd << 7) | ((0x01 << 25) | RV64_OP_REG);
  }

  // B8G_OP_AND -> and rd, ra, rb
  if (op === B8G_OP_AND) {
    return (rb << 20) | (ra << 15) | (rd << 7) | ((0x07 << 12) | RV64_OP_REG);
  }

  // B8G_OP_OR -> or rd, ra, rb
  if (op === B8G_OP_OR) {
    return (rb << 20) | (ra << 15) | (rd << 7) | ((0x06 << 12) | RV64_OP_REG);
  }

  // B8G_OP_XOR -> xor rd, ra, rb
  if (op === B8G_OP_XOR) {
    return (rb << 20) | (ra << 15) | (rd << 7) | ((0x04 << 12) | RV64_OP_REG);
  }

  // B8G_OP_SHL -> sll rd, ra, rb
  if (op === B8G_OP_SHL) {
    return (rb << 20) | (ra << 15) | (rd << 7) | ((0x01 << 12) | RV64_OP_REG);
  }

  // B8G_OP_SHR -> srl rd, ra, rb
  if (op === B8G_OP_SHR) {
    return (rb << 20) | (ra << 15) | (rd << 7) | ((0x05 << 12) | RV64_OP_REG);
  }

  // B8G_OP_GATE -> custom-0 b8g.gate rd, ra, rb
  if (op === B8G_OP_GATE) {
    return (rb << 20) | (ra << 15) | (rd << 7) | RV64_OP_CUSTOM0;
  }

  // B8G_OP_CWIPE -> custom-0 b8g.cwipe x0, ra, x0
  if (op === B8G_OP_CWIPE) {
    return (ra << 15) | ((0x01 << 25) | (0x01 << 12) | RV64_OP_CUSTOM0);
  }

  // B8G_OP_KICK -> custom-0 b8g.kick rd, x0, x0
  if (op === B8G_OP_KICK) {
    return (rd << 7) | ((0x02 << 25) | (0x02 << 12) | RV64_OP_CUSTOM0);
  }

  // Fallback: RISC-V NOP (addi x0, x0, 0 = 0x00000013)
  return RV64_OP_IMM;
}
