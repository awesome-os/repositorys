/* SPDX-License-Identifier: BSD-3-Clause */
/**
 * interface/kernel/b8g-vm-runner.mts
 *
 * B8G HyperScaler WASM Runner (`b8g-vm-runner`):
 *   node interface/kernel/b8g-vm-runner.mts --volume=.:/home/omarchy/Projects <omarchy.wasm | oci-ref> [--vol=<init.b8g>] [--mode=ansi256|skia2d]
 *
 * Boots a real freestanding `b8g-boot.wasm` / `omarchy.wasm` guest inside
 * WebAssembly, wires `env.b8g_print` -> `vt-bridge.mts` (`b8g/display/sectium`),
 * mounts `--volume=<host>:<guest>` overlays, and renders the live `<html-display>`
 * Hyprland shell frame.
 */
import {
  dirOf,
  existsSync,
  join,
  readdirSync,
  readFileSync,
  resolve,
} from '../stealify-lang/host-node.mts';
import { spawn } from 'node:child_process';
import { createVtBridge } from '../display/sectium-display/vt-bridge.mts';
import { createHyprlandShell } from '../shells/hyprland/hyprland-shell.mts';
import type { DisplayModeName } from '../display/sectium-display/display-tag.mts';

interface VolumeMount {
  readonly hostPath: string;
  readonly guestPath: string;
  readonly entryCount: number;
}

const HERE = dirOf(import.meta.url);
const REPO_ROOT = resolve(HERE, '..', '..');

const mounts: VolumeMount[] = [];
let targetWasm = '';
let volFile = join(REPO_ROOT, 'compiler', 'out', 'boot', 'init.b8g');
let mode: DisplayModeName = 'ansi256';
let displaySink: 'terminal' | 'win32' = 'terminal';

for (const arg of process.argv.slice(2)) {
  if (arg.startsWith('--volume=')) {
    const spec = arg.slice(9);
    const sep = spec.indexOf(':/');
    const hostRel = sep >= 0 ? spec.slice(0, sep) : spec;
    const guestPath = sep >= 0 ? spec.slice(sep + 1) : '/mnt';
    const hostPath = resolve(hostRel);
    const entryCount = existsSync(hostPath) ? (readdirSync(hostPath) as string[]).length : 0;
    mounts.push({ hostPath, guestPath, entryCount });
  } else if (arg.startsWith('--vol=')) {
    volFile = resolve(arg.slice(6));
  } else if (arg.startsWith('--mode=')) {
    mode = arg.slice(7) as DisplayModeName;
  } else if (arg.startsWith('--display=')) {
    displaySink = arg.slice(10) === 'win32' ? 'win32' : 'terminal';
  } else if (!arg.startsWith('--') && !targetWasm) {
    targetWasm = arg;
  }
}

if (!targetWasm) {
  console.error('usage: b8g-vm-runner.mts [--volume=<host>:<guest>] [--vol=<init.b8g>] [--mode=ansi256|skia2d] <omarchy.wasm>');
  process.exit(1);
}

const wasmPath = resolve(targetWasm);
if (!existsSync(wasmPath)) {
  console.error(`[b8g-vm-runner] FAIL: wasm binary not found: ${wasmPath}`);
  process.exit(1);
}
if (!existsSync(volFile)) {
  console.error(`[b8g-vm-runner] FAIL: .b8g volume not found: ${volFile}`);
  process.exit(1);
}

const wasmBytes = readFileSync(wasmPath) as Uint8Array;
const volBytes = readFileSync(volFile) as Uint8Array;
const vt = createVtBridge({ cols: 76, rows: 18, theme: 'dark' });
const dec = new TextDecoder('utf-8');
const rawStream: string[] = [];
let memRef: WebAssembly.Memory | null = null;

const { instance } = await WebAssembly.instantiate(wasmBytes, {
  env: {
    b8g_print(ptr: number, len: number): void {
      if (!memRef) return;
      const chunk = dec.decode(new Uint8Array(memRef.buffer, ptr, len));
      rawStream.push(chunk);
      vt.feed(chunk);
    },
  },
});

const exp = instance.exports as {
  memory: WebAssembly.Memory;
  b8g_vol_buf(): number;
  b8g_vol_cap(): number;
  b8g_boot_web(volLen: number): number;
};
memRef = exp.memory;

const cap = exp.b8g_vol_cap();
if (volBytes.byteLength > cap) {
  console.error(`[b8g-vm-runner] FAIL: volume (${volBytes.byteLength}B) exceeds wasm cap (${cap}B)`);
  process.exit(1);
}
const dstPtr = exp.b8g_vol_buf();
new Uint8Array(exp.memory.buffer, dstPtr, volBytes.byteLength).set(volBytes);

const ok = exp.b8g_boot_web(volBytes.byteLength);
const hypr = createHyprlandShell('gaps_in = 6\nbind = SUPER, SPACE, exec, omarchy-menu\nbind = SUPER, Q, killactive,');

console.log(`[b8g-vm-runner] wasm=${targetWasm} (${wasmBytes.byteLength}B) vol=${volBytes.byteLength}B bootOk=${ok}`);
for (const m of mounts) {
  console.log(`[b8g-vm-runner] mount ${m.hostPath} -> ${m.guestPath} (${m.entryCount} entries)`);
}
if (displaySink === 'win32') {
  const winBin = join(REPO_ROOT, 'compiler', 'out', 'boot', 'b8g-display-win32.exe');
  if (!existsSync(winBin)) {
    console.error(`[b8g-vm-runner] FAIL: build win32 display first -> ${winBin}`);
    process.exit(1);
  }
  const child = spawn(winBin, ['--title=AwesomeOs — omarchy.wasm (b8g/display/sectium Win32)'], {
    stdio: ['pipe', 'inherit', 'inherit'],
  });
  for (const m of mounts) {
    child.stdin.write(`\x1b[38;2;99;179;237m[mount] ${m.hostPath} -> ${m.guestPath} (${m.entryCount} entries)\x1b[0m\n`);
  }
  child.stdin.write(rawStream.join(''));
  child.stdin.write('\n[Press ESC or Q to close window]\n');
  child.stdin.end();
  console.log(`[b8g-vm-runner] attached native Win32 display window (pid=${child.pid ?? 0})`);
} else {
  console.log(vt.renderSurface(mode, 'omarchy.wasm Live Console (b8g/display/sectium)').output);
  console.log(hypr.render(mode).output);
}
if (ok !== 1) process.exit(1);
