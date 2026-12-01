/* SPDX-License-Identifier: BSD-3-Clause */
/**
 * interface/stealify-lang/capability-matrix.mts
 *
 * Zero-Node pluggable Capability Adapter Matrix for AwesomeOs (`fs`, `net`,
 * `proc`, `display`) mapped onto the 5 native `B8G-SI` verbs.
 *
 * Any runtime (Node/Win32, Browser OPFS + File Picker, IndexedDB, WASM-SQLite
 * over `.b8g`, Web Worker `b8g-wasi.mts`, or WHP/KVM VirtIO) drops in only
 * the adapters it provides. Missing capabilities fail closed (`B8G_CAP_DENIED`).
 */
import type { DisplayModeName, RenderedDisplay } from '../display/sectium-display/display-tag.mts';

export type FsBackendKind =
  | 'memory-b8g'
  | 'central-oci'
  | 'browser-opfs'
  | 'browser-file-picker'
  | 'browser-indexeddb'
  | 'wasm-sqlite-b8g'
  | 'virtio-blk-fs';

export type NetBackendKind =
  | 'denied'
  | 'named-pipe'
  | 'mtls-socket'
  | 'browser-fetch'
  | 'browser-webtransport'
  | 'virtio-net';

export type ProcBackendKind =
  | 'denied'
  | 'b8g-kernel-vol'
  | 'web-worker-wasm'
  | 'host-exec'
  | 'vmm-whp-kvm';

export interface B8gFsAdapter {
  readonly kind: FsBackendKind;
  read(pathOrDigest: string): Promise<Uint8Array | null>;
  write?(pathOrDigest: string, data: Uint8Array): Promise<void>;
  list?(prefix?: string): Promise<string[]>;
}

export interface B8gNetAdapter {
  readonly kind: NetBackendKind;
  send(target: string, payload: Uint8Array): Promise<Uint8Array>;
}

export interface B8gProcAdapter {
  readonly kind: ProcBackendKind;
  spawn(unitRef: string, args?: readonly string[]): Promise<{ exitCode: number; stdout: Uint8Array }>;
}

export interface B8gDisplayAdapter {
  readonly hostMaxMode: DisplayModeName;
  present(frame: RenderedDisplay): void;
}

export interface B8gCapabilityBundle {
  readonly fs: B8gFsAdapter;
  readonly net: B8gNetAdapter;
  readonly proc: B8gProcAdapter;
  readonly display: B8gDisplayAdapter;
}

/** Fail-closed default adapters (zero ambient authority). */
export const DENIED_NET: B8gNetAdapter = {
  kind: 'denied',
  async send(target: string): Promise<Uint8Array> {
    throw new Error(`B8G_CAP_DENIED: net capability not granted for '${target}'`);
  },
};

export const DENIED_PROC: B8gProcAdapter = {
  kind: 'denied',
  async spawn(unitRef: string): Promise<{ exitCode: number; stdout: Uint8Array }> {
    throw new Error(`B8G_CAP_DENIED: proc capability not granted for '${unitRef}'`);
  },
};

/** Portable in-memory CoW `.b8g` FS adapter (works in Browser, Workers, Deno, Bun, Node). */
export function createMemoryFsAdapter(seed: Record<string, Uint8Array> = {}): B8gFsAdapter {
  const store = new Map<string, Uint8Array>(Object.entries(seed));
  return {
    kind: 'memory-b8g',
    async read(k: string): Promise<Uint8Array | null> { return store.get(k) ?? null; },
    async write(k: string, d: Uint8Array): Promise<void> { store.set(k, new Uint8Array(d)); },
    async list(prefix = ''): Promise<string[]> {
      return [...store.keys()].filter((k) => k.startsWith(prefix)).sort();
    },
  };
}

/** Compose a capability bundle from drop-in adapters (anything omitted fails closed). */
export function composeCapabilities(
  partial: Partial<B8gCapabilityBundle> = {},
): B8gCapabilityBundle {
  return {
    fs: partial.fs ?? createMemoryFsAdapter(),
    net: partial.net ?? DENIED_NET,
    proc: partial.proc ?? DENIED_PROC,
    display: partial.display ?? {
      hostMaxMode: 'ansi256',
      present: (frame) => { console.log(frame.output); },
    },
  };
}

/** Canonical Browser Stack capability descriptor (OPFS + WebTransport + Worker WASM + WebGPU). */
export const BROWSER_CAPABILITY_MATRIX = {
  fs: ['browser-opfs', 'browser-file-picker', 'browser-indexeddb', 'wasm-sqlite-b8g'] as const,
  net: ['browser-fetch', 'browser-webtransport'] as const,
  proc: ['web-worker-wasm'] as const,
  display: ['vt100', 'vt220', 'ansi256', 'kitty', 'skia2d', 'vmm-virtio'] as const,
} as const;
