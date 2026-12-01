/* SPDX-License-Identifier: BSD-3-Clause */
/**
 * interface/stealify-lang/types.mts
 *
 * Zero-cost erasable machine scalar aliases and Torque-style hardware ISA
 * intrinsics for StealifyLang `.mts` sources.
 *
 * - In JS/Node dev mode: scalar types erase cleanly, and `b8gGate` runs as JS.
 * - In `stealify-cc --target=b8g-b8g`: `b8gGate`, `b8gKick`, and `b8gAsm`
 *   lower directly to single 32-bit `b8g-b8g` hardware instructions.
 */
export type bool = boolean;
export type i32 = number;
export type u32 = number;
export type i64 = number;
export type u64 = number;
export type f64 = number;

/** 1-cycle hardware capability gate (`B8G_OP_GATE` on `b8g-b8g`). */
export function b8gGate(callerMask: u64, reqMask: u64): u32 {
  return ((callerMask & reqMask) ^ reqMask) === 0 ? 1 : 0;
}

/** 1-cycle hardware Mode B ring kick (`B8G_OP_KICK` on `b8g-b8g`). */
export function b8gKick(maxOps: u32): u32 {
  return maxOps;
}

/** Bounds- & tag-checked 64-bit capability load (`B8G_OP_CLD` on `b8g-b8g`). */
export function b8gLoad(_capReg: u32, _byteOffset: u64): u64 {
  return 0;
}

/** Bounds- & tag-checked 64-bit capability store (`B8G_OP_CST` on `b8g-b8g`). */
export function b8gStore(_capReg: u32, _byteOffset: u64, value: u64): u64 {
  return value;
}

/** Zero-zombie RAM wipe + clear capability tag (`B8G_OP_CWIPE` on `b8g-b8g`). */
export function b8gWipe(_capReg: u32): u32 {
  return 0;
}

/** Raw 32-bit `b8g-b8g` instruction emit (`b8g_insn(op, rd, ra, rb, imm14)`). */
export function b8gAsm(
  op: u32,
  rd: u32,
  ra: u32,
  rb: u32,
  imm14: u32,
): u64 {
  return ((op & 0x3f) << 26) | ((rd & 0xf) << 22) | ((ra & 0xf) << 18) |
         ((rb & 0xf) << 14) | (imm14 & 0x3fff);
}

/* --- Public JS/TS Host Bridge Contracts --- */

export interface B8gAbiAddon {
  readonly abiVersion: number;
  loadComponent<T extends Record<string, unknown>>(
    libraryPath: string,
    moduleName: string,
  ): T;
}

export const B8G_DISPLAY = {
  HEADLESS: 0,
  BACKGROUND: 1,
  INTERACTIVE: 2,
  SECTIUM_ART: 3,
} as const;

export const B8G_LATTICE_OK = 0;

export interface StealifyDemoComponent extends Record<string, unknown> {
  readonly version: number;
  readonly lang: string;
  readonly capCount: number;
  add(a: number, b: number): number;
  latticeMeetMask(maskA: number, maskB: number): number;
  checkAdmissibility(
    callerMask: number,
    reqMask: number,
    callerDisplay: number,
    reqDisplay: number,
  ): number;
  greet(name: string): string;
}
