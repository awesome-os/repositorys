/* SPDX-License-Identifier: BSD-3-Clause */
/**
 * interface/core/wasi/b8g-wasi.mts
 *
 * Runtime-independent WASI Preview 1 host (`b8g-wasi`) — zero `node:*` imports,
 * zero Wasmer, zero Emscripten. Runs unmodified `wasi_snapshot_preview1` `.wasm`
 * binaries identically in Browser, Node.js, Deno, Bun, Workers, or `b8g-es` by
 * projecting WASI syscalls onto pluggable B8G-SI host callbacks.
 */

export const WASI_ESUCCESS = 0;
export const WASI_EBADF = 8;
export const WASI_EINVAL = 28;
export const WASI_ENOENT = 44;
export const WASI_ENOSYS = 52;
export const WASI_EROFS = 69;

const WASI_OFLAGS_CREAT = 1;
const WASI_OFLAGS_TRUNC = 8;
const WASI_RIGHT_FD_WRITE = 1n << 6n;

export interface B8gCowOverlaySnapshot {
  readonly written: Record<string, Uint8Array>;
  readonly deleted: string[];
}

export interface B8gMountedVolume {
  (path: string): Uint8Array | undefined;
  readonly overlay: Map<string, Uint8Array>;
  readonly tombstones: Set<string>;
  readFile(path: string): Uint8Array | undefined;
  writeFile(path: string, data: Uint8Array | string): void;
  unlinkFile(path: string): boolean;
  listEntries(): string[];
  exportCowOverlay(): B8gCowOverlaySnapshot;
}

/**
 * Pluggable 5-verb B8G-SI host surface injected into `b8g-wasi`.
 * Any runtime (Node.js, Browser, Worker, or native OCI) supplies FS via
 * `casRead` (e.g. `mountB8gVolume(bytes)`) and network/pipes via `streamPush`/`streamPull`.
 */
export interface B8gWasiHost {
  readonly args?: readonly string[];
  readonly env?: Readonly<Record<string, string>>;
  readonly onStdout?: (chunk: string) => void;
  readonly onStderr?: (chunk: string) => void;
  readonly casRead?: ((path: string) => Uint8Array | undefined) | B8gMountedVolume;
  readonly casWrite?: (path: string, data: Uint8Array) => void;
  readonly casUnlink?: (path: string) => boolean;
  readonly streamPush?: (handle: number, data: Uint8Array) => number;
  readonly streamPull?: (handle: number, maxLen: number) => Uint8Array | undefined;
  readonly nowNs?: () => bigint;
  readonly randomFill?: (dst: Uint8Array) => void;
}

function isMountedVolume(
  fn: B8gWasiHost['casRead'],
): fn is B8gMountedVolume {
  return typeof fn === 'function' && 'writeFile' in fn && 'unlinkFile' in fn;
}

/**
 * Zero-copy `.b8g` Volume reader (`B8G_VTABLE_MAGIC_V3 = 0x42384733`) with an
 * in-memory writable Copy-on-Write (CoW) RAM overlay and deletion tombstones.
 */
export function mountB8gVolume(vol: Uint8Array): B8gMountedVolume {
  const dv = new DataView(vol.buffer, vol.byteOffset, vol.byteLength);
  const dec = new TextDecoder();
  const enc = new TextEncoder();
  const baseEntries = new Map<string, Uint8Array>();
  const overlay = new Map<string, Uint8Array>();
  const tombstones = new Set<string>();

  if (vol.byteLength >= 48 && dv.getUint32(0, true) === 0x42384733 && dv.getUint32(8, true) === 3) {
    const count = Number(dv.getBigUint64(16, true));
    for (let i = 0; i < count; ++i) {
      const off = 48 + i * 64;
      if (off + 64 > vol.byteLength) break;
      const boff = Number(dv.getBigUint64(off + 8, true));
      const blen = Number(dv.getBigUint64(off + 16, true));
      let nend = off + 24;
      while (nend < off + 63 && vol[nend] !== 0) nend++;
      const name = dec.decode(vol.subarray(off + 24, nend));
      if (boff + blen <= vol.byteLength) {
        baseEntries.set(name, vol.subarray(boff, boff + blen));
      }
    }
  }

  const normalize = (rawPath: string): string => rawPath.replace(/^\/+/, '');

  const readFile = (rawPath: string): Uint8Array | undefined => {
    const clean = normalize(rawPath);
    if (tombstones.has(clean)) return undefined;
    const cow = overlay.get(clean);
    if (cow !== undefined) return cow;
    return baseEntries.get(clean);
  };

  const writeFile = (rawPath: string, data: Uint8Array | string): void => {
    const clean = normalize(rawPath);
    const bytes = typeof data === 'string' ? enc.encode(data) : new Uint8Array(data);
    tombstones.delete(clean);
    overlay.set(clean, bytes);
  };

  const unlinkFile = (rawPath: string): boolean => {
    const clean = normalize(rawPath);
    const inOverlay = overlay.delete(clean);
    const inBase = baseEntries.has(clean) && !tombstones.has(clean);
    if (baseEntries.has(clean)) {
      tombstones.add(clean);
    }
    return inOverlay || inBase;
  };

  const listEntries = (): string[] => {
    const names = new Set<string>();
    for (const k of baseEntries.keys()) {
      if (!tombstones.has(k)) names.add(k);
    }
    for (const k of overlay.keys()) {
      names.add(k);
    }
    return Array.from(names).sort();
  };

  const exportCowOverlay = (): B8gCowOverlaySnapshot => {
    const written: Record<string, Uint8Array> = {};
    for (const [k, v] of overlay.entries()) {
      written[k] = new Uint8Array(v);
    }
    return {
      written,
      deleted: Array.from(tombstones).sort(),
    };
  };

  return Object.assign(readFile, {
    overlay,
    tombstones,
    readFile,
    writeFile,
    unlinkFile,
    listEntries,
    exportCowOverlay,
  });
}

class WasiExit extends Error {
  readonly code: number;
  constructor(code: number) {
    super(`wasi proc_exit(${code})`);
    this.code = code;
  }
}

export function createB8gWasiImports(
  getMemory: () => WebAssembly.Memory,
  host: B8gWasiHost = {},
): Record<string, WebAssembly.ImportValue> {
  const dec = new TextDecoder();
  const enc = new TextEncoder();
  const args = (host.args ?? ['b8g-wasi']).map((s) => enc.encode(`${s}\0`));
  const envs = Object.entries(host.env ?? {}).map(([k, v]) => enc.encode(`${k}=${v}\0`));
  const outFn = host.onStdout ?? ((s: string) => console.log(s));
  const errFn = host.onStderr ?? ((s: string) => console.error(s));
  const nowNs = host.nowNs ?? (() => BigInt(Math.floor(performance.now() * 1e6)));
  const randFill = host.randomFill ?? ((b: Uint8Array) => { globalThis.crypto.getRandomValues(b); });

  const view = (): DataView => new DataView(getMemory().buffer);
  const bytes = (): Uint8Array => new Uint8Array(getMemory().buffer);

  const casWrite =
    host.casWrite ??
    (isMountedVolume(host.casRead)
      ? (p: string, d: Uint8Array) => host.casRead.writeFile(p, d)
      : undefined);
  const casUnlink =
    host.casUnlink ??
    (isMountedVolume(host.casRead)
      ? (p: string) => host.casRead.unlinkFile(p)
      : undefined);

  /* Virtual FD table: 0=stdin, 1=stdout, 2=stderr, 3=preopen "/" (CAS), 4+=open CAS/stream handles */
  interface OpenFd {
    data?: Uint8Array;
    pos: number;
    streamHandle?: number;
    path?: string;
    writable?: boolean;
  }
  const fds = new Map<number, OpenFd>();
  let nextFd = 4;

  return {
    args_sizes_get(argcPtr: number, bufSzPtr: number): number {
      const dv = view();
      let total = 0;
      for (const a of args) total += a.length;
      dv.setUint32(argcPtr, args.length, true);
      dv.setUint32(bufSzPtr, total, true);
      return WASI_ESUCCESS;
    },
    args_get(argvPtr: number, bufPtr: number): number {
      const dv = view();
      const mem = bytes();
      let off = bufPtr;
      for (let i = 0; i < args.length; ++i) {
        dv.setUint32(argvPtr + i * 4, off, true);
        mem.set(args[i], off);
        off += args[i].length;
      }
      return WASI_ESUCCESS;
    },
    environ_sizes_get(cntPtr: number, bufSzPtr: number): number {
      const dv = view();
      let total = 0;
      for (const e of envs) total += e.length;
      dv.setUint32(cntPtr, envs.length, true);
      dv.setUint32(bufSzPtr, total, true);
      return WASI_ESUCCESS;
    },
    environ_get(envPtr: number, bufPtr: number): number {
      const dv = view();
      const mem = bytes();
      let off = bufPtr;
      for (let i = 0; i < envs.length; ++i) {
        dv.setUint32(envPtr + i * 4, off, true);
        mem.set(envs[i], off);
        off += envs[i].length;
      }
      return WASI_ESUCCESS;
    },
    fd_write(fd: number, iovsPtr: number, iovsLen: number, nwrittenPtr: number): number {
      const dv = view();
      const mem = bytes();
      let written = 0;
      if (fd === 1 || fd === 2) {
        let text = '';
        for (let i = 0; i < iovsLen; ++i) {
          const ptr = dv.getUint32(iovsPtr + i * 8, true);
          const len = dv.getUint32(iovsPtr + i * 8 + 4, true);
          text += dec.decode(mem.subarray(ptr, ptr + len));
          written += len;
        }
        if (text.length > 0) (fd === 1 ? outFn : errFn)(text);
        dv.setUint32(nwrittenPtr, written, true);
        return WASI_ESUCCESS;
      }
      const entry = fds.get(fd);
      if (entry?.streamHandle !== undefined && host.streamPush) {
        for (let i = 0; i < iovsLen; ++i) {
          const ptr = dv.getUint32(iovsPtr + i * 8, true);
          const len = dv.getUint32(iovsPtr + i * 8 + 4, true);
          written += host.streamPush(entry.streamHandle, mem.subarray(ptr, ptr + len));
        }
        dv.setUint32(nwrittenPtr, written, true);
        return WASI_ESUCCESS;
      }
      if (entry?.writable && entry.path !== undefined && casWrite) {
        let totalLen = 0;
        for (let i = 0; i < iovsLen; ++i) {
          totalLen += dv.getUint32(iovsPtr + i * 8 + 4, true);
        }
        const cur = entry.data ?? new Uint8Array(0);
        const needed = entry.pos + totalLen;
        const nextBuf = needed > cur.length ? new Uint8Array(needed) : new Uint8Array(cur.length);
        nextBuf.set(cur);
        for (let i = 0; i < iovsLen; ++i) {
          const ptr = dv.getUint32(iovsPtr + i * 8, true);
          const len = dv.getUint32(iovsPtr + i * 8 + 4, true);
          if (len > 0) {
            nextBuf.set(mem.subarray(ptr, ptr + len), entry.pos);
            entry.pos += len;
            written += len;
          }
        }
        entry.data = nextBuf;
        casWrite(entry.path, nextBuf);
        dv.setUint32(nwrittenPtr, written, true);
        return WASI_ESUCCESS;
      }
      return WASI_EBADF;
    },
    fd_read(fd: number, iovsPtr: number, iovsLen: number, nreadPtr: number): number {
      const entry = fds.get(fd);
      if (!entry) return WASI_EBADF;
      const dv = view();
      const mem = bytes();
      let total = 0;
      for (let i = 0; i < iovsLen; ++i) {
        const ptr = dv.getUint32(iovsPtr + i * 8, true);
        const len = dv.getUint32(iovsPtr + i * 8 + 4, true);
        if (entry.data) {
          const avail = Math.min(len, entry.data.length - entry.pos);
          if (avail > 0) {
            mem.set(entry.data.subarray(entry.pos, entry.pos + avail), ptr);
            entry.pos += avail;
            total += avail;
          }
        } else if (entry.streamHandle !== undefined && host.streamPull) {
          const chunk = host.streamPull(entry.streamHandle, len);
          if (chunk && chunk.length > 0) {
            const take = Math.min(len, chunk.length);
            mem.set(chunk.subarray(0, take), ptr);
            total += take;
          }
        }
      }
      dv.setUint32(nreadPtr, total, true);
      return WASI_ESUCCESS;
    },
    fd_fdstat_get(fd: number, statPtr: number): number {
      if (fd > 3 && !fds.has(fd)) return WASI_EBADF;
      const dv = view();
      dv.setUint8(statPtr, fd === 3 ? 3 : fd <= 2 ? 2 : 4); // 3=dir, 2=char, 4=regular
      dv.setUint16(statPtr + 2, 0, true);
      dv.setBigUint64(statPtr + 8, 0n, true);
      dv.setBigUint64(statPtr + 16, 0n, true);
      return WASI_ESUCCESS;
    },
    fd_prestat_get(fd: number, bufPtr: number): number {
      if (fd !== 3 || !host.casRead) return WASI_EBADF;
      const dv = view();
      dv.setUint8(bufPtr, 0); // preopentype: dir
      dv.setUint32(bufPtr + 4, 1, true); // "/" length = 1
      return WASI_ESUCCESS;
    },
    fd_prestat_dir_name(fd: number, pathPtr: number, pathLen: number): number {
      if (fd !== 3 || !host.casRead || pathLen < 1) return WASI_EBADF;
      bytes()[pathPtr] = 0x2f; // "/"
      return WASI_ESUCCESS;
    },
    path_open(
      dirFd: number, _dirflags: number, pathPtr: number, pathLen: number,
      oflags: number, baseRights: bigint, _inhRights: bigint, _fdflags: number,
      openedFdPtr: number,
    ): number {
      if (dirFd !== 3 || !host.casRead) return WASI_EBADF;
      const name = dec.decode(bytes().subarray(pathPtr, pathPtr + pathLen));
      const wantCreate = (oflags & WASI_OFLAGS_CREAT) !== 0;
      const wantTrunc = (oflags & WASI_OFLAGS_TRUNC) !== 0;
      const wantWrite = wantCreate || wantTrunc || (baseRights & WASI_RIGHT_FD_WRITE) !== 0n;
      if (wantWrite) {
        if (!casWrite) return WASI_EROFS;
        const existing = host.casRead(name);
        if (!existing && !wantCreate) return WASI_ENOENT;
        const initial = wantTrunc || !existing ? new Uint8Array(0) : new Uint8Array(existing);
        if (wantTrunc || !existing) {
          casWrite(name, initial);
        }
        const fd = nextFd++;
        fds.set(fd, { data: initial, pos: 0, path: name, writable: true });
        view().setUint32(openedFdPtr, fd, true);
        return WASI_ESUCCESS;
      }
      const blob = host.casRead(name);
      if (!blob) return WASI_ENOENT;
      const fd = nextFd++;
      fds.set(fd, { data: blob, pos: 0, path: name, writable: false });
      view().setUint32(openedFdPtr, fd, true);
      return WASI_ESUCCESS;
    },
    path_unlink_file(dirFd: number, pathPtr: number, pathLen: number): number {
      if (dirFd !== 3 || !host.casRead) return WASI_EBADF;
      if (!casUnlink) return WASI_EROFS;
      const name = dec.decode(bytes().subarray(pathPtr, pathPtr + pathLen));
      return casUnlink(name) ? WASI_ESUCCESS : WASI_ENOENT;
    },
    fd_close(fd: number): number {
      fds.delete(fd);
      return WASI_ESUCCESS;
    },
    fd_seek(): number { return WASI_ENOSYS; },
    clock_time_get(_id: number, _prec: bigint, timePtr: number): number {
      view().setBigUint64(timePtr, nowNs(), true);
      return WASI_ESUCCESS;
    },
    random_get(bufPtr: number, bufLen: number): number {
      randFill(bytes().subarray(bufPtr, bufPtr + bufLen));
      return WASI_ESUCCESS;
    },
    proc_exit(code: number): never {
      throw new WasiExit(code);
    },
  };
}

export interface B8gWasiResult {
  readonly exitCode: number;
  readonly stdout: string;
  readonly stderr: string;
}

export async function runWasi(
  wasmBytes: BufferSource,
  host: B8gWasiHost = {},
): Promise<B8gWasiResult> {
  let stdout = '';
  let stderr = '';
  let memory: WebAssembly.Memory | null = null;
  const imports = createB8gWasiImports(() => {
    if (!memory) throw new Error('b8g-wasi: wasm module exports no memory');
    return memory;
  }, {
    ...host,
    onStdout: (s) => { stdout += s; host.onStdout?.(s); },
    onStderr: (s) => { stderr += s; host.onStderr?.(s); },
  });

  const { instance } = await WebAssembly.instantiate(wasmBytes, {
    wasi_snapshot_preview1: imports,
  });
  memory = instance.exports.memory as WebAssembly.Memory;
  const start = instance.exports._start as (() => void) | undefined;
  let exitCode = 0;
  if (typeof start === 'function') {
    try {
      start();
    } catch (err) {
      if (err instanceof WasiExit) exitCode = err.code;
      else throw err;
    }
  }
  return { exitCode, stdout, stderr };
}
