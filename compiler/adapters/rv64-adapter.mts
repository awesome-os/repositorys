// SPDX-License-Identifier: BSD-3-Clause
//
// compiler/adapters/rv64-adapter.mts - Self-hosted StealifyLang b8g-b8g -> RV64IM + custom-0
// 1-to-1 hardware instruction adapter.
//
// Maps b8g-b8g architectural registers r0..r15 directly onto physical RISC-V 64
// registers x10..x25 (a0..a7, s2..s9), translating standard ALU/immediate/return
// opcodes to RV64IM and capability/policy opcodes (GATE, CWIPE, KICK) to the
// RISC-V `custom-0` (0x0B) hardware extension space.
//
// Runs identically as native ESM in Node.js AND as Function-Granular OCI 1.1
// (`application/vnd.b8g.fn.v1`) blobs on the AwesomeOs Tier-1 x86_64 JIT.

import type { u32 } from '../../interface/stealify-lang/types.mts';

export const RV64_OP_REG: u32 = 0x33;
export const RV64_OP_IMM: u32 = 0x13;
export const RV64_OP_JALR: u32 = 0x67;
export const RV64_OP_CUSTOM0: u32 = 0x0B;

export const RV64_REG_BASE: u32 = 10; // b8g r0..r15 -> rv64 x10..x25 (a0..a7, s2..s9)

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
  let rd: u32 = ((insn >> 22) & 0x0F) + 10;
  let ra: u32 = ((insn >> 18) & 0x0F) + 10;
  let rb: u32 = ((insn >> 14) & 0x0F) + 10;
  let imm: u32 = insn & 0xFFF;

  // B8G_OP_HALT (0x00) / B8G_OP_RET (0x2D) -> jalr x0, x1, 0 (RET = 0x00008067)
  if (op === 0x00 || op === 0x2D) {
    return (1 << 15) | 0x67;
  }

  // B8G_OP_MOVI (0x01) -> addi rd, x0, imm12
  if (op === 0x01) {
    return (imm << 20) | (rd << 7) | 0x13;
  }

  // B8G_OP_MOV (0x08) -> addi rd, ra, 0
  if (op === 0x08) {
    return (ra << 15) | (rd << 7) | 0x13;
  }

  // B8G_OP_ADD (0x02) -> add rd, ra, rb (funct7=0x00, funct3=0x0, op=0x33)
  if (op === 0x02) {
    return (rb << 20) | (ra << 15) | (rd << 7) | 0x33;
  }

  // B8G_OP_SUB (0x03) -> sub rd, ra, rb (funct7=0x20, funct3=0x0, op=0x33)
  if (op === 0x03) {
    return (0x20 << 25) | (rb << 20) | (ra << 15) | (rd << 7) | 0x33;
  }

  // B8G_OP_MUL (0x04) -> mul rd, ra, rb (RV64M: funct7=0x01, funct3=0x0, op=0x33)
  if (op === 0x04) {
    return (0x01 << 25) | (rb << 20) | (ra << 15) | (rd << 7) | 0x33;
  }

  // B8G_OP_AND (0x05) -> and rd, ra, rb (funct7=0x00, funct3=0x7, op=0x33)
  if (op === 0x05) {
    return (rb << 20) | (ra << 15) | (0x07 << 12) | (rd << 7) | 0x33;
  }

  // B8G_OP_OR (0x06) -> or rd, ra, rb (funct7=0x00, funct3=0x6, op=0x33)
  if (op === 0x06) {
    return (rb << 20) | (ra << 15) | (0x06 << 12) | (rd << 7) | 0x33;
  }

  // B8G_OP_XOR (0x07) -> xor rd, ra, rb (funct7=0x00, funct3=0x4, op=0x33)
  if (op === 0x07) {
    return (rb << 20) | (ra << 15) | (0x04 << 12) | (rd << 7) | 0x33;
  }

  // B8G_OP_SHL (0x09) -> sll rd, ra, rb (funct7=0x00, funct3=0x1, op=0x33)
  if (op === 0x09) {
    return (rb << 20) | (ra << 15) | (0x01 << 12) | (rd << 7) | 0x33;
  }

  // B8G_OP_SHR (0x0A) -> srl rd, ra, rb (funct7=0x00, funct3=0x5, op=0x33)
  if (op === 0x0A) {
    return (rb << 20) | (ra << 15) | (0x05 << 12) | (rd << 7) | 0x33;
  }

  // B8G_OP_GATE (0x20) -> custom-0 b8g.gate rd, ra, rb (funct7=0x00, funct3=0x0, op=0x0B)
  if (op === 0x20) {
    return (rb << 20) | (ra << 15) | (rd << 7) | 0x0B;
  }

  // B8G_OP_CWIPE (0x13) -> custom-0 b8g.cwipe x0, ra, x0 (funct7=0x01, funct3=0x1, op=0x0B)
  if (op === 0x13) {
    return (0x01 << 25) | (ra << 15) | (0x01 << 12) | 0x0B;
  }

  // B8G_OP_KICK (0x21) -> custom-0 b8g.kick rd, x0, x0 (funct7=0x02, funct3=0x2, op=0x0B)
  if (op === 0x21) {
    return (0x02 << 25) | (0x02 << 12) | (rd << 7) | 0x0B;
  }

  // Fallback: RISC-V NOP (addi x0, x0, 0 = 0x00000013)
  return 0x13;
}
