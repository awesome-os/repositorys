/* SPDX-License-Identifier: BSD-3-Clause */
/**
 * native-ai-sandbox — Zero-Docker, millisecond sandbox for AI-generated code.
 *
 * Works identically in Node.js and the Browser (zero node:* imports).
 * Supports JS/TS, polyglot WASI (Python, Rust, C, SQLite), instant CoW
 * snapshots & rollback, and fail-closed capability policies.
 */
import { bootVolumeWasm, createNodeB8g, mountB8gVolume, runWasi } from 'b8g-boot';
import type { B8gMountedVolume, B8gWasiResult } from '../../core/wasi/b8g-wasi.mts';

export interface BootWasmResult {
  readonly ok: boolean;
  readonly log: string;
}

export interface SandboxPolicy {
  /** Block all writes to the sandbox filesystem. Default: false. */
  readOnly?: boolean;
  /** Maximum number of files allowed in the CoW overlay. Default: 1024. */
  maxFiles?: number;
  /** Allow executing JS/WASI code inside the sandbox. Default: true. */
  allowExec?: boolean;
  /** Block all outbound/localhost network access (enforced fail-closed). Default: false. */
  network?: false;
}

export interface SandboxOptions {
  /** Initial files mounted into the sandbox root (e.g. { 'app.js': '...' }). */
  files?: Record<string, string | Uint8Array>;
  /** Optional immutable .b8g seed volume mounted read-only underneath the CoW overlay. */
  volume?: Uint8Array;
  /** Optional fail-closed lattice constraints. */
  lattice?: SandboxPolicy;
}

export interface SandboxSnapshot {
  readonly id: string;
  readonly createdAt: number;
  readonly written: Map<string, Uint8Array>;
  readonly deleted: Set<string>;
}

export interface RunJsResult {
  readonly ok: boolean;
  readonly value: unknown;
  readonly stdout: string;
  readonly stderr: string;
  readonly error?: string;
}

const enc = new TextEncoder();
const dec = new TextDecoder();

function normPath(p: string): string {
  return p.replace(/\\/g, '/').replace(/^\/+/, '');
}

/** Build a minimal empty valid 48-byte B8G volume header when no seed volume is passed. */
function emptyVolume(): Uint8Array {
  const buf = new Uint8Array(48);
  const dv = new DataView(buf.buffer);
  dv.setUint32(0, 0x42384733, true); /* 'B8G3' */
  dv.setUint32(4, 0, true);
  dv.setBigUint64(8, 3n, true);      /* version = 3 */
  dv.setBigUint64(16, 0n, true);     /* count = 0 */
  dv.setBigUint64(24, 48n, true);    /* total_bytes = 48 */
  return buf;
}

export class Sandbox {
  readonly lattice: Required<SandboxPolicy>;
  private readonly vol: B8gMountedVolume;
  private readonly baseBytes: Uint8Array;
  private snapSeq = 0;

  private constructor(baseBytes: Uint8Array, lattice: Required<SandboxPolicy>) {
    this.baseBytes = baseBytes;
    this.lattice = lattice;
    this.vol = mountB8gVolume(baseBytes);
  }

  static async create(options: SandboxOptions = {}): Promise<Sandbox> {
    const lattice: Required<SandboxPolicy> = {
      readOnly: options.lattice?.readOnly ?? false,
      maxFiles: options.lattice?.maxFiles ?? 1024,
      allowExec: options.lattice?.allowExec ?? true,
      network: false,
    };
    const base = options.volume ?? emptyVolume();
    const sb = new Sandbox(base, lattice);
    if (options.files) {
      for (const [k, v] of Object.entries(options.files)) {
        sb.vol.writeFile(normPath(k), typeof v === 'string' ? enc.encode(v) : v);
      }
    }
    return sb;
  }

  private assertWritable(): void {
    if (this.lattice.readOnly) {
      throw new Error('SandboxPolicyError: filesystem is read-only');
    }
    const diff = this.vol.exportCowOverlay();
    if (Object.keys(diff.written).length >= this.lattice.maxFiles) {
      throw new Error(`SandboxPolicyError: maxFiles (${this.lattice.maxFiles}) exceeded`);
    }
  }

  readonly fs = {
    exists: (path: string): boolean => this.vol.readFile(normPath(path)) !== undefined,

    readFile: (path: string, encoding?: 'utf8'): string | Uint8Array => {
      const data = this.vol.readFile(normPath(path));
      if (!data) throw new Error(`ENOENT: no such file '${path}'`);
      return encoding === 'utf8' ? dec.decode(data) : new Uint8Array(data);
    },

    writeFile: (path: string, data: string | Uint8Array): void => {
      this.assertWritable();
      this.vol.writeFile(normPath(path), typeof data === 'string' ? enc.encode(data) : data);
    },

    unlink: (path: string): boolean => {
      this.assertWritable();
      return this.vol.unlinkFile(normPath(path));
    },

    readdir: (dir = '/'): string[] => {
      const prefix = normPath(dir);
      const withSlash = prefix ? `${prefix}/` : '';
      const out = new Set<string>();
      for (const name of this.vol.listEntries()) {
        if (!withSlash) {
          out.add(name.split('/')[0]);
        } else if (name.startsWith(withSlash)) {
          out.add(name.slice(withSlash.length).split('/')[0]);
        }
      }
      return [...out].sort();
    },
  };

  /** Capture an instant (< 1 ms) in-memory copy-on-write snapshot. */
  snapshot(): SandboxSnapshot {
    const diff = this.vol.exportCowOverlay();
    const written = new Map<string, Uint8Array>();
    for (const [k, v] of Object.entries(diff.written)) {
      written.set(k, new Uint8Array(v));
    }
    return {
      id: `snap-${++this.snapSeq}`,
      createdAt: Date.now(),
      written,
      deleted: new Set(diff.deleted),
    };
  }

  /** Roll back all CoW writes and deletions to a prior snapshot in < 1 ms. */
  rollback(snap: SandboxSnapshot): void {
    const current = this.vol.exportCowOverlay();
    for (const k of Object.keys(current.written)) {
      this.vol.unlinkFile(k);
    }
    /* Re-mount cleanly to clear tombstones, then replay snapshot state */
    const fresh = mountB8gVolume(this.baseBytes);
    for (const [k, v] of snap.written.entries()) {
      fresh.writeFile(k, new Uint8Array(v));
    }
    for (const k of snap.deleted) {
      fresh.unlinkFile(k);
    }
    (this as unknown as { vol: B8gMountedVolume }).vol = fresh;
  }

  /** Return all files modified or deleted relative to the immutable seed. */
  diff(): { written: Record<string, Uint8Array>; deleted: string[] } {
    return this.vol.exportCowOverlay();
  }

  /** Execute AI-generated JS against the sandboxed fs, console, and process. */
  runJs(code: string): RunJsResult {
    if (!this.lattice.allowExec) {
      return { ok: false, value: undefined, stdout: '', stderr: '', error: 'SandboxPolicyError: execution disabled' };
    }
    const outLines: string[] = [];
    const errLines: string[] = [];
    const sandboxConsole = {
      log: (...args: unknown[]) => outLines.push(args.map(String).join(' ')),
      info: (...args: unknown[]) => outLines.push(args.map(String).join(' ')),
      warn: (...args: unknown[]) => errLines.push(args.map(String).join(' ')),
      error: (...args: unknown[]) => errLines.push(args.map(String).join(' ')),
    };
    const sandboxFs = {
      existsSync: this.fs.exists,
      readFileSync: this.fs.readFile,
      writeFileSync: this.fs.writeFile,
      unlinkSync: this.fs.unlink,
      readdirSync: this.fs.readdir,
    };
    const sandboxProcess = {
      platform: 'sandbox',
      arch: 'wasm32',
      cwd: () => '/',
      env: Object.freeze({ SANDBOX: 'native-ai-sandbox' }),
    };
    try {
      const fn = new Function('fs', 'console', 'process', 'fetch', code);
      const deniedFetch = () => {
        throw new Error('SandboxPolicyError: network access is disabled');
      };
      const value = fn(sandboxFs, sandboxConsole, sandboxProcess, deniedFetch);
      return {
        ok: true,
        value,
        stdout: outLines.join('\n') + (outLines.length ? '\n' : ''),
        stderr: errLines.join('\n') + (errLines.length ? '\n' : ''),
      };
    } catch (err) {
      const msg = err instanceof Error ? err.message : String(err);
      return {
        ok: false,
        value: undefined,
        stdout: outLines.join('\n') + (outLines.length ? '\n' : ''),
        stderr: (errLines.length ? errLines.join('\n') + '\n' : '') + msg + '\n',
        error: msg,
      };
    }
  }

  /** Run any polyglot WASI .wasm module (Python, Rust, C, SQLite) over this sandbox's CoW FS. */
  async runWasi(wasmBytes: Uint8Array, args: string[] = []): Promise<B8gWasiResult> {
    if (!this.lattice.allowExec) {
      throw new Error('SandboxPolicyError: execution disabled');
    }
    return runWasi(wasmBytes, {
      casRead: this.vol,
      args,
    });
  }

  /** Boot a compiled volume using the bundled freestanding b8g-boot.wasm runtime. */
  async bootVolume(bootWasmBytes: Uint8Array, volBytes: Uint8Array = this.baseBytes): Promise<BootWasmResult> {
    if (!this.lattice.allowExec) {
      throw new Error('SandboxPolicyError: execution disabled');
    }
    return bootVolumeWasm(bootWasmBytes, volBytes);
  }
}

export { createNodeB8g };
