/* SPDX-License-Identifier: BSD-3-Clause */
/**
 * interface/stealify-lang/host-lo.mts
 *
 * 100% Node-free V8 / `lo` Host Adapter for AwesomeOs (`0` `node:*` imports,
 * `0` `child_process`, `0` libuv).
 *
 * Drop-in replacement for `host-node.mts` when executing directly inside
 * `lo` / `sectium-es` (`libv8_monolith`), binding native C11 modules
 * (`whp-linux.dll`, `b8g-display-win32.dll`, `vk-probe.dll`) via `b8g-lo-abi.h`
 * over a shared 64-byte-aligned `SharedArrayBuffer` (`B8G_ARENA_V1`).
 */

export interface LoCoreBinding {
  dlopen(path: string, flags?: number): number;
  dlsym(handle: number, symbol: string): number;
  dlclose?(handle: number): void;
  read_file?(path: string): Uint8Array;
  write_file?(path: string, data: Uint8Array): number;
  cwd?(): string;
  bind_fastcall?(addr: number, ret: string, params: readonly string[]): (...args: number[]) => number;
}

export interface LoGlobal {
  readonly core: LoCoreBinding;
  readonly version?: { lo?: string; v8?: string };
  ptr?(buf: ArrayBufferView): number;
}

export interface B8gLoModuleHandle {
  readonly path: string;
  readonly handle: number;
  readonly arena: SharedArrayBuffer;
  readonly arenaView: Uint8Array;
  init(): number;
  step(op: number, arg?: number): number;
  close(): void;
}

export function getLo(): LoGlobal | null {
  const g = globalThis as unknown as { lo?: LoGlobal };
  return g.lo && g.lo.core ? g.lo : null;
}

export function isLoRuntime(): boolean {
  return getLo() !== null;
}

/** Pure-JS POSIX/Win32 path helpers (zero `node:path`). */
export function normalizePath(p: string): string {
  return p.replace(/\\/g, '/').replace(/\/+/g, '/');
}

export function dirname(p: string): string {
  const n = normalizePath(p).replace(/\/$/, '');
  const idx = n.lastIndexOf('/');
  return idx <= 0 ? (idx === 0 ? '/' : '.') : n.slice(0, idx);
}

export function join(...parts: string[]): string {
  return normalizePath(parts.filter(Boolean).join('/'));
}

export function resolve(...parts: string[]): string {
  const lo = getLo();
  const base = lo?.core.cwd ? lo.core.cwd() : '.';
  let acc = '';
  for (const part of parts) {
    if (!part) continue;
    const n = normalizePath(part);
    if (n.startsWith('/') || /^[a-zA-Z]:\//.test(n)) acc = n;
    else acc = acc ? `${acc}/${n}` : `${normalizePath(base)}/${n}`;
  }
  const segs: string[] = [];
  for (const s of acc.split('/')) {
    if (!s || s === '.') continue;
    if (s === '..' && segs.length > 0 && !segs[segs.length - 1].endsWith(':')) segs.pop();
    else segs.push(s);
  }
  return acc.startsWith('/') ? `/${segs.join('/')}` : segs.join('/');
}

export function dirOf(importMetaUrl: string): string {
  const cleaned = importMetaUrl.replace(/^file:\/\/\/?/, '');
  return dirname(cleaned);
}

/**
 * Dynamically link any `b8g-lo-abi.h` C11 module (.dll / .so) directly into
 * the current V8 process address space over a shared `SharedArrayBuffer` (`B8G_ARENA_V1`).
 */
export function loadB8gLoModule(modulePath: string, arenaBytes = 4 * 1024 * 1024): B8gLoModuleHandle {
  const lo = getLo();
  if (!lo) {
    throw new Error(`[host-lo] 'globalThis.lo' not present — run inside lo / sectium-es to link ${modulePath}`);
  }
  const handle = lo.core.dlopen(modulePath, 1);
  if (!handle) throw new Error(`[host-lo] dlopen failed: ${modulePath}`);

  const symInit = lo.core.dlsym(handle, 'b8g_mod_init');
  const symStep = lo.core.dlsym(handle, 'b8g_mod_step');
  const symClose = lo.core.dlsym(handle, 'b8g_mod_close');
  if (!symInit || !symStep || !symClose) {
    lo.core.dlclose?.(handle);
    throw new Error(`[host-lo] missing 4-symbol b8g_mod_* exports in ${modulePath}`);
  }

  const arena = new SharedArrayBuffer(arenaBytes);
  const arenaView = new Uint8Array(arena);
  const arenaPtr = lo.ptr ? lo.ptr(arenaView) : 0;

  const fnInit = lo.core.bind_fastcall?.(symInit, 'i32', ['u64', 'u64']);
  const fnStep = lo.core.bind_fastcall?.(symStep, 'i64', ['u32', 'u64']);
  const fnClose = lo.core.bind_fastcall?.(symClose, 'void', []);

  return {
    path: modulePath,
    handle,
    arena,
    arenaView,
    init: () => (fnInit ? fnInit(arenaPtr, arenaBytes) : 0),
    step: (op: number, arg = 0) => (fnStep ? fnStep(op, arg) : 0),
    close: () => {
      fnClose?.();
      lo.core.dlclose?.(handle);
    },
  };
}
