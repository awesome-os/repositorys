/* SPDX-License-Identifier: BSD-3-Clause */
/**
 * compiler/holo-compiler/stealify-lexer.mts
 *
 * Stage-3 self-hosted StealifyLang character & operator lexer/precedence
 * classifier mirroring `src/stealify/stealify-ast.h` 1-to-1.
 *
 * Pure, auditable, zero-@ `.mts` leaf functions compilable directly by
 * `holo-build --target=b8g-b8g` and executable natively in Node.js.
 */
import type { u32 } from '../../interface/stealify-lang/types.mts';

export const SL_OP_ADD: u32 = 0;
export const SL_OP_SUB: u32 = 1;
export const SL_OP_MUL: u32 = 2;
export const SL_OP_BAND: u32 = 3;
export const SL_OP_BOR: u32 = 4;
export const SL_OP_BXOR: u32 = 5;
export const SL_OP_SHL: u32 = 6;
export const SL_OP_SHR: u32 = 7;
export const SL_OP_EQ: u32 = 8;
export const SL_OP_NE: u32 = 9;
export const SL_OP_LT: u32 = 10;
export const SL_OP_LE: u32 = 11;
export const SL_OP_GT: u32 = 12;
export const SL_OP_GE: u32 = 13;
export const SL_OP_LAND: u32 = 14;
export const SL_OP_LOR: u32 = 15;

/** Returns 1 for ASCII whitespace (' ', '\t', '\n', '\r'), else 0. */
export function lexIsSpace(ch: u32): u32 {
  if (ch === 32 || ch === 9 || ch === 10 || ch === 13) {
    return 1;
  }
  return 0;
}

/** Returns 1 for ASCII decimal digit ('0'..'9'), else 0. */
export function lexIsDigit(ch: u32): u32 {
  if (ch >= 48 && ch <= 57) {
    return 1;
  }
  return 0;
}

/** Returns 1 for ASCII hexadecimal digit ('0'..'9', 'a'..'f', 'A'..'F'), else 0. */
export function lexIsHexDigit(ch: u32): u32 {
  if (ch >= 48 && ch <= 57) {
    return 1;
  }
  if (ch >= 97 && ch <= 102) {
    return 1;
  }
  if (ch >= 65 && ch <= 70) {
    return 1;
  }
  return 0;
}

/** Returns 1 for identifier start ('a'..'z', 'A'..'Z', '_'), else 0. */
export function lexIsIdentStart(ch: u32): u32 {
  if (ch >= 97 && ch <= 122) {
    return 1;
  }
  if (ch >= 65 && ch <= 90) {
    return 1;
  }
  if (ch === 95) {
    return 1;
  }
  return 0;
}

/** Returns 1 for identifier continuation ('a'..'z', 'A'..'Z', '_', '0'..'9'), else 0. */
export function lexIsIdentCont(ch: u32): u32 {
  if (ch >= 97 && ch <= 122) {
    return 1;
  }
  if (ch >= 65 && ch <= 90) {
    return 1;
  }
  if (ch === 95) {
    return 1;
  }
  if (ch >= 48 && ch <= 57) {
    return 1;
  }
  return 0;
}

/** Returns 0..15 for valid ASCII hex digit, else 255. */
export function lexHexVal(ch: u32): u32 {
  if (ch >= 48 && ch <= 57) {
    return ch - 48;
  }
  if (ch >= 97 && ch <= 102) {
    return ch - 87;
  }
  if (ch >= 65 && ch <= 70) {
    return ch - 55;
  }
  return 255;
}

/**
 * Returns exact binary operator precedence for `SL_OP_*` (1..10), else 0:
 *   LOR=1, LAND=2, BOR=3, BXOR=4, BAND=5, EQ/NE=6,
 *   LT/LE/GT/GE=7, SHL/SHR=8, ADD/SUB=9, MUL=10.
 */
export function lexBinopPrec(opKind: u32): u32 {
  if (opKind === SL_OP_LOR) {
    return 1;
  }
  if (opKind === SL_OP_LAND) {
    return 2;
  }
  if (opKind === SL_OP_BOR) {
    return 3;
  }
  if (opKind === SL_OP_BXOR) {
    return 4;
  }
  if (opKind === SL_OP_BAND) {
    return 5;
  }
  if (opKind === SL_OP_EQ || opKind === SL_OP_NE) {
    return 6;
  }
  if (opKind >= SL_OP_LT && opKind <= SL_OP_GE) {
    return 7;
  }
  if (opKind === SL_OP_SHL || opKind === SL_OP_SHR) {
    return 8;
  }
  if (opKind === SL_OP_ADD || opKind === SL_OP_SUB) {
    return 9;
  }
  if (opKind === SL_OP_MUL) {
    return 10;
  }
  return 0;
}
