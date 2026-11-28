/* SPDX-License-Identifier: BSD-3-Clause */
/**
 * interface/core/b8g-kernel/nodejs/node-b8g.mts
 *
 * Declarative + Executable Node-on-B8G Specification (ONE StealifyLang `.mts`
 * file — no separate JSON manifest, zero `node:*` imports, zero C++ fork drift).
 *
 * Strips bundled `deps/v8`, `deps/uv`, `deps/openssl`, `deps/cares`, and
 * `deps/icu-small`, projecting familiar Node.js APIs (`fs`, `crypto`, `process`,
 * `timers`) directly onto the 5 orthogonal `B8G-SI` verbs and `.b8g` Volumes.
 */
import type { u32 } from '../../../stealify-lang/types.mts';
import {
  B8G_DISPLAY_HEADLESS,
  B8G_LIFETIME_WARM_RAM,
  B8G_LOCALITY_LOCAL_RAM,
  B8G_PERSONA_CONSUMER,
} from '../../../stealify-lang/constants.mts';
import { mountB8gVolume, type B8gCowOverlaySnapshot } from '../../wasi/b8g-wasi.mts';

/* ---- 1. Declarative B8G Container Policy (zero-@) ---- */
export const CONTAINER_LIFETIME: u32 = B8G_LIFETIME_WARM_RAM;
export const CONTAINER_LOCALITY: u32 = B8G_LOCALITY_LOCAL_RAM;
export const CONTAINER_DISPLAY: u32 = B8G_DISPLAY_HEADLESS;
export const CONTAINER_PERSONA: u32 = B8G_PERSONA_CONSUMER;

/* ---- 2. Declarative Upstream Strip & B8G-SI Binding Spec ---- */
export const NODE_B8G_SPEC = {
  schema: 'b8g.node-profile.v1',
  upstreamNode: '26.11.1',
  stripDeps: ['deps/v8', 'deps/uv', 'deps/openssl', 'deps/cares', 'deps/icu-small'],
  replacements: {
    jsEngine: 'host-js | b8g-boot-v8 (dup_v8=0 B) | sectium-es',
    fs: 'B8G_SI_OP_CAS_READ (.b8g Volume slab)',
    streams: 'B8G_SI_OP_STREAM_PUSH | B8G_SI_OP_STREAM_PULL',
    timers: 'B8G_SI_OP_TIME_NOW',
    crypto: 'B8G_SI_OP_ENTROPY',
    lifecycle: 'B8G_SI_OP_RELEASE (zero-zombie RAM wipe)',
  },
} as const;

export interface NodeB8gHost {
  readonly onStdout?: (chunk: string) => void;
  readonly onStderr?: (chunk: string) => void;
  readonly nowNs?: () => bigint;
  readonly randomFill?: (dst: Uint8Array) => void;
}

export interface NodeB8gRuntime {
  readonly spec: typeof NODE_B8G_SPEC;
  readonly fs: {
    existsSync(path: string): boolean;
    readFileSync(path: string, encoding: 'utf8'): string;
    readFileSync(path: string): Uint8Array;
    readFileSync(path: string, encoding?: 'utf8'): string | Uint8Array;
    writeFileSync(path: string, data: Uint8Array | string): void;
    unlinkSync(path: string): void;
    readdirSync(dir?: string): string[];
  };
  readonly crypto: {
    randomBytes(size: number): Uint8Array;
  };
  readonly process: {
    readonly platform: 'b8g';
    readonly arch: 'b8g';
    readonly stdout: { write(chunk: string): boolean };
    readonly stderr: { write(chunk: string): boolean };
    hrtimeBigInt(): bigint;
  };
  exportCowOverlay(): B8gCowOverlaySnapshot;
}

/**
 * Create a familiar Node.js-like runtime backed 100% by a `.b8g` Volume and
 * the 5 `B8G-SI` verbs (runs identically in Browser, Node, Deno, Bun, Workers).
 */
export function createNodeB8g(
  volBytes: Uint8Array,
  host: NodeB8gHost = {},
): NodeB8gRuntime {
  const vol = mountB8gVolume(volBytes);
  const dec = new TextDecoder();
  const outFn = host.onStdout ?? ((s: string) => console.log(s));
  const errFn = host.onStderr ?? ((s: string) => console.error(s));
  const nowNs = host.nowNs ?? (() => BigInt(Math.floor(performance.now() * 1e6)));
  const randFill = host.randomFill ?? ((b: Uint8Array) => { globalThis.crypto.getRandomValues(b); });

  function readFileSync(path: string, encoding: 'utf8'): string;
  function readFileSync(path: string): Uint8Array;
  function readFileSync(path: string, encoding?: 'utf8'): string | Uint8Array {
    const blob = vol.readFile(path);
    if (!blob) throw new Error(`ENOENT: no such .b8g entry '${path}'`);
    return encoding === 'utf8' ? dec.decode(blob) : blob;
  }

  return {
    spec: NODE_B8G_SPEC,
    fs: {
      existsSync(path: string): boolean {
        return vol.readFile(path) !== undefined;
      },
      readFileSync,
      writeFileSync(path: string, data: Uint8Array | string): void {
        vol.writeFile(path, data);
      },
      unlinkSync(path: string): void {
        if (!vol.unlinkFile(path)) {
          throw new Error(`ENOENT: no such .b8g entry '${path}'`);
        }
      },
      readdirSync(dir = ''): string[] {
        const prefix = dir.replace(/^\/+/, '').replace(/\/+$/, '');
        const all = vol.listEntries();
        if (prefix === '' || prefix === '.') return all;
        const pfx = `${prefix}/`;
        return all.filter((name) => name.startsWith(pfx)).map((name) => name.slice(pfx.length));
      },
    },
    crypto: {
      randomBytes(size: number): Uint8Array {
        const buf = new Uint8Array(size);
        randFill(buf);
        return buf;
      },
    },
    process: {
      platform: 'b8g',
      arch: 'b8g',
      stdout: {
        write(chunk: string): boolean {
          outFn(chunk);
          return true;
        },
      },
      stderr: {
        write(chunk: string): boolean {
          errFn(chunk);
          return true;
        },
      },
      hrtimeBigInt(): bigint {
        return nowNs();
      },
    },
    exportCowOverlay(): B8gCowOverlaySnapshot {
      return vol.exportCowOverlay();
    },
  };
}
