// SPDX-License-Identifier: BSD-3-Clause
//
// compiler/adapters/wasm32-adapter.mts - Self-hosted StealifyLang b8g-b8g -> WebAssembly MVP (wasm32)
// i64.* bytecode adapter.
//
// Pure, auditable, zero-@ StealifyLang leaf functions importing canonical B8G-ISA
// opcodes from `../../interface/stealify-lang/constants.mts`.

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
  B8G_OP_BEQ,
  B8G_OP_BNE,
  B8G_OP_BLT,
  B8G_OP_CALL,
  B8G_OP_RET,
} from '../../interface/stealify-lang/constants.mts';

// Map a 6-bit b8g-b8g opcode to its WebAssembly MVP (wasm32) i64.* opcode byte.
export function b8gToWasmOpcode(op: u32): u32 {
  if (op === B8G_OP_HALT || op === B8G_OP_RET) {
    return 0x0F;
  }
  if (op === B8G_OP_MOVI) {
    return 0x42;
  }
  if (op === B8G_OP_ADD) {
    return 0x7C;
  }
  if (op === B8G_OP_SUB) {
    return 0x7D;
  }
  if (op === B8G_OP_MUL) {
    return 0x7E;
  }
  if (op === B8G_OP_AND) {
    return 0x83;
  }
  if (op === B8G_OP_OR) {
    return 0x84;
  }
  if (op === B8G_OP_XOR) {
    return 0x85;
  }
  if (op === B8G_OP_SHL) {
    return 0x86;
  }
  if (op === B8G_OP_SHR) {
    return 0x88;
  }
  if (op === B8G_OP_BEQ) {
    return 0x51;
  }
  if (op === B8G_OP_BNE) {
    return 0x52;
  }
  if (op === B8G_OP_BLT) {
    return 0x54;
  }
  if (op === B8G_OP_CALL) {
    return 0x10;
  }
  return 0x01;
}

// Encode WebAssembly `local.get idx` (0..127) as 2-byte little-endian [0x20, idx & 0x7F].
export function wasmEncodeLocalGet(idx: u32): u32 {
  return 0x20 | ((idx & 0x7F) << 8);
}

// Encode WebAssembly `local.set idx` (0..127) as 2-byte little-endian [0x21, idx & 0x7F].
export function wasmEncodeLocalSet(idx: u32): u32 {
  return 0x21 | ((idx & 0x7F) << 8);
}

// Encode a 14-bit unsigned integer (0..16383) as 1- or 2-byte LEB128 packed little-endian.
export function wasmEncodeUleb14(val: u32): u32 {
  if (val < 128) {
    return val;
  }
  return ((val & 0x7F) | 0x80) | (((val >> 7) & 0x7F) << 8);
}

// Return the net operand stack reduction for a b8g-b8g opcode:
// 1 for binary ALU ops (pops 2, pushes 1 -> net -1), 0 for MOVI/MOV/RET/HALT and others.
export function wasmOpStackDelta(op: u32): u32 {
  if (
    op === B8G_OP_ADD ||
    op === B8G_OP_SUB ||
    op === B8G_OP_MUL ||
    op === B8G_OP_AND ||
    op === B8G_OP_OR ||
    op === B8G_OP_XOR ||
    op === B8G_OP_SHL ||
    op === B8G_OP_SHR
  ) {
    return 1;
  }
  if (
    op === B8G_OP_MOVI ||
    op === B8G_OP_MOV ||
    op === B8G_OP_RET ||
    op === B8G_OP_HALT
  ) {
    return 0;
  }
  return 0;
}
