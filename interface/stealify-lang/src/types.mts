/* SPDX-License-Identifier: BSD-3-Clause */
/**
 * src/types.mts - Public TypeScript contracts for StealifyLang & B8G Policy.
 */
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

export const B8G_POLICY_OK = 0;

export interface StealifyDemoComponent extends Record<string, unknown> {
  readonly version: number;
  readonly lang: string;
  readonly capCount: number;
  add(a: number, b: number): number;
  policyMeetMask(maskA: number, maskB: number): number;
  checkAdmissibility(
    callerMask: number,
    reqMask: number,
    callerDisplay: number,
    reqDisplay: number,
  ): number;
  greet(name: string): string;
}
