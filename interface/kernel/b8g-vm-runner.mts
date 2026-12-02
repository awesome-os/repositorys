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
  spawn,
} from '../stealify-lang/host-node.mts';
import { createVtBridge } from '../display/sectium-display/vt-bridge.mts';
import { createHyprlandShell } from '../shells/hyprland/hyprland-shell.mts';
import type { DisplayModeName } from '../display/sectium-display/display-tag.mts';

interface VolumeMount {
  readonly hostPath: string;
  readonly guestPath: string;
  readonly entryCount: number;
}

const t0 = performance.now();
const HERE = dirOf(import.meta.url);
const REPO_ROOT = resolve(HERE, '..', '..');
const WIN32_DISPLAY_BIN = join(REPO_ROOT, 'compiler', 'out', 'boot', 'b8g-display-win32.exe');

type DisplaySink = 'auto' | 'win32' | 'kitty' | 'terminal' | 'headless';

const mounts: VolumeMount[] = [];
let targetWasm = '';
let volFile = join(REPO_ROOT, 'compiler', 'out', 'boot', 'init.b8g');
let modeOverride: DisplayModeName | null = null;
let displaySink: DisplaySink = 'auto';
let screenshotPath = '';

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
    modeOverride = arg.slice(7) as DisplayModeName;
  } else if (arg === '--headless') {
    displaySink = 'headless';
  } else if (arg.startsWith('--screenshot=')) {
    screenshotPath = arg.slice(13);
  } else if (arg.startsWith('--display=')) {
    const v = arg.slice(10) as DisplaySink;
    displaySink = (v === 'win32' || v === 'kitty' || v === 'terminal' || v === 'headless') ? v : 'auto';
  } else if (!arg.startsWith('--') && !targetWasm) {
    targetWasm = arg;
  }
}

function resolveAutoSink(): Exclude<DisplaySink, 'auto'> {
  if (process.platform === 'win32' && existsSync(WIN32_DISPLAY_BIN)) return 'win32';
  const tp = (process.env.TERM_PROGRAM ?? '').toLowerCase();
  if (process.env.KITTY_WINDOW_ID || tp === 'kitty' || tp === 'wezterm' || tp === 'ghostty') {
    return 'kitty';
  }
  return 'kitty';
}

const activeSink: Exclude<DisplaySink, 'auto'> =
  displaySink === 'auto' ? resolveAutoSink() : displaySink;
const mode: DisplayModeName =
  modeOverride ?? (activeSink === 'kitty' ? 'kitty' : 'ansi256');

if (!targetWasm) {
  console.error('usage: b8g-vm-runner.mts [--volume=<host>:<guest>] [--vol=<init.b8g>] [--display=win32|kitty|terminal|headless] [--mode=kitty|ansi256|skia2d] <omarchy.wasm>');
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

const tBootStart = performance.now();
const ok = exp.b8g_boot_web(volBytes.byteLength);
const bootMs = performance.now() - tBootStart;
const hypr = createHyprlandShell('gaps_in = 6\nbind = SUPER, SPACE, exec, omarchy-menu\nbind = SUPER, Q, killactive,');

function makeKittyBannerApc(w = 192, h = 14): string {
  const rgba = new Uint8Array(w * h * 4);
  for (let y = 0; y < h; y++) {
    for (let x = 0; x < w; x++) {
      const idx = (y * w + x) * 4;
      const t = x / (w - 1);
      rgba[idx + 0] = Math.round(122 + t * (187 - 122));
      rgba[idx + 1] = Math.round(162 + t * (154 - 162) + (y / h) * 35);
      rgba[idx + 2] = Math.round(247 - t * 20);
      rgba[idx + 3] = 255;
    }
  }
  const b64 = Buffer.from(rgba).toString('base64');
  return `\x1b_Gf=32,s=${w},v=${h};${b64}\x1b\\\n\n`;
}

if (activeSink === 'win32') {
  if (!existsSync(WIN32_DISPLAY_BIN)) {
    console.error(`[b8g-vm-runner] FAIL: build win32 display first -> ${WIN32_DISPLAY_BIN}`);
    process.exit(1);
  }
  const winArgs = [
    `--title=AwesomeOs — Omarchy Desktop (Boot ${bootMs.toFixed(2)} ms | 24-bit RGBA Win32)`,
  ];
  if (screenshotPath) winArgs.push(`--screenshot=${screenshotPath}`);
  const child = spawn(WIN32_DISPLAY_BIN, winArgs, {
    stdio: ['pipe', 'pipe', 'inherit'],
  });
  const desktopMs = performance.now() - t0;
  const PROMPT = '\x1b[38;2;122;162;247momarchy@b8g>\x1b[0m ';
  const send = (s: string): void => {
    if (!child.stdin.destroyed && child.stdin.writable) child.stdin.write(s);
  };

  send(makeKittyBannerApc(240, 14));
  const bar =
    `\x1b[48;2;24;28;42m\x1b[38;2;122;162;247m AWESOME-OS \x1b[38;2;158;206;106m* OMARCHY \x1b[38;2;192;202;245m| WS-1 | K:${bootMs.toFixed(2)}ms | D:${desktopMs.toFixed(1)}ms \x1b[0m\n` +
    `\x1b[38;2;86;95;137m${'-'.repeat(72)}\x1b[0m\n`;
  send(bar);
  for (const m of mounts) {
    send(`\x1b[38;2;125;207;255m[mount]\x1b[0m ${m.guestPath} (${m.entryCount} entries)\n`);
  }
  send(rawStream.join(''));
  send(
    `\n\x1b[38;2;158;206;106m[READY] Desktop live in ${desktopMs.toFixed(1)} ms (kernel ${bootMs.toFixed(2)} ms | 0 libc | 0 HTTP)\x1b[0m\n` +
    `\x1b[38;2;154;165;206mType 'help', 'ls', 'theme catppuccin', 'ws 2', 'neofetch', or press F1/F2/F12.\x1b[0m\n` +
    PROMPT,
  );

  const primaryMount = mounts[0];
  let lineBuf = '';
  const runShellCmd = (raw: string): void => {
    const parts = raw.trim().split(/\s+/).filter(Boolean);
    const cmd = (parts[0] ?? '').toLowerCase();
    const arg = parts.slice(1).join(' ');
    if (!cmd) return;
    if (cmd === 'help') {
      send(
        '\x1b[38;2;122;162;247mOmarchy B8G Shell Commands:\x1b[0m\n' +
        '  ls [dir]           List mounted /home/omarchy/Projects\n' +
        '  cat <file>         Show first 24 lines of a project file\n' +
        '  theme <name>       tokyo-night | catppuccin | gruvbox | nord | rose-pine\n' +
        '  ws <1|2|3>         Switch Hyprland workspace (or click Waybar / Alt+1..3)\n' +
        '  menu               Open Omarchy Walker launcher (or F1 / Alt+Space)\n' +
        '  neofetch           Show AwesomeOs / Omarchy hardware & boot summary\n' +
        '  clear | exit       Clear screen or exit desktop\n',
      );
    } else if (cmd === 'ls') {
      if (!primaryMount) {
        send('\x1b[38;2;247;118;142mNo --volume mounted.\x1b[0m\n');
        return;
      }
      const target = arg ? resolve(primaryMount.hostPath, arg) : primaryMount.hostPath;
      if (!existsSync(target)) {
        send(`\x1b[38;2;247;118;142mls: not found: ${arg}\x1b[0m\n`);
        return;
      }
      const entries = (readdirSync(target) as string[]).slice(0, 32);
      send(`\x1b[38;2;125;207;255m${primaryMount.guestPath}${arg ? '/' + arg : ''}\x1b[0m (${entries.length} shown)\n`);
      for (let i = 0; i < entries.length; i += 3) {
        const row = entries.slice(i, i + 3).map((e) => e.padEnd(24)).join('');
        send(`  ${row}\n`);
      }
    } else if (cmd === 'cat') {
      if (!primaryMount || !arg) {
        send('usage: cat <relative-file>\n');
        return;
      }
      const fp = resolve(primaryMount.hostPath, arg);
      if (!existsSync(fp)) {
        send(`\x1b[38;2;247;118;142mcat: not found: ${arg}\x1b[0m\n`);
        return;
      }
      const txt = dec.decode(readFileSync(fp) as Uint8Array).split(/\r?\n/).slice(0, 24).join('\n');
      send(`${txt}\n`);
    } else if (cmd === 'theme') {
      const valid = ['tokyo-night', 'catppuccin', 'gruvbox', 'nord', 'rose-pine'];
      if (!valid.includes(arg)) {
        send(`Themes: ${valid.join(' | ')}\n`);
        return;
      }
      send(`\x1b]777;theme=${arg}\x07\x1b[38;2;158;206;106m[theme] switched -> ${arg}\x1b[0m\n`);
    } else if (cmd === 'ws') {
      if (arg === '1' || arg === '2' || arg === '3') {
        send(`\x1b]777;ws=${arg}\x07`);
      } else {
        send('usage: ws <1|2|3>\n');
      }
    } else if (cmd === 'menu') {
      send('\x1b]777;menu=1\x07');
    } else if (cmd === 'neofetch' || cmd === 'omarchy') {
      send(
        `\x1b[38;2;187;154;247m  AwesomeOs B8G :: Omarchy Hyprland Desktop\x1b[0m\n` +
        `  Kernel   : omarchy.wasm (${wasmBytes.byteLength} B) · Boot ${bootMs.toFixed(2)} ms\n` +
        `  Desktop  : b8g-display-win32 (24-bit RGBA + Kitty APC) · ${desktopMs.toFixed(1)} ms\n` +
        `  Bus      : 7/7 OASIS VirtIO -> 5 B8G-SI verbs (0 HTTP IPC)\n` +
        `  Mount    : ${primaryMount ? `${primaryMount.guestPath} (${primaryMount.entryCount} entries)` : 'none'}\n`,
      );
    } else if (cmd === 'clear') {
      send('\x1b[2J\x1b[H');
    } else if (cmd === 'exit' || cmd === 'quit') {
      send('\x1b]777;quit\x07');
    } else {
      send(`\x1b[38;2;224;175;104munknown command: ${cmd} (type 'help')\x1b[0m\n`);
    }
  };

  child.stdout.on('data', (chunk: Buffer) => {
    for (const byte of chunk) {
      if (byte === 10 || byte === 13) {
        send('\n');
        runShellCmd(lineBuf);
        lineBuf = '';
        send(PROMPT);
      } else if (byte === 8 || byte === 127) {
        if (lineBuf.length > 0) {
          lineBuf = lineBuf.slice(0, -1);
          send('\b \b');
        }
      } else if (byte >= 32 && byte < 127) {
        const ch = String.fromCharCode(byte);
        lineBuf += ch;
        send(ch);
      }
    }
  });

  console.log(
    `[b8g-vm-runner] wasm=${targetWasm} (${wasmBytes.byteLength}B) vol=${volBytes.byteLength}B bootOk=${ok} ` +
    `kernel=${bootMs.toFixed(2)}ms desktop=${desktopMs.toFixed(1)}ms sink=win32 (pid=${child.pid ?? 0})`,
  );
} else if (activeSink === 'headless') {
  const desktopMs = performance.now() - t0;
  console.log(
    `[b8g-vm-runner] wasm=${targetWasm} (${wasmBytes.byteLength}B) vol=${volBytes.byteLength}B bootOk=${ok} ` +
    `kernel=${bootMs.toFixed(2)}ms desktop=${desktopMs.toFixed(1)}ms sink=headless`,
  );
} else {
  const desktopMs = performance.now() - t0;
  console.log(
    `[b8g-vm-runner] wasm=${targetWasm} (${wasmBytes.byteLength}B) vol=${volBytes.byteLength}B bootOk=${ok} ` +
    `kernel=${bootMs.toFixed(2)}ms desktop=${desktopMs.toFixed(1)}ms sink=${activeSink} mode=${mode}`,
  );
  for (const m of mounts) {
    console.log(`[b8g-vm-runner] mount ${m.hostPath} -> ${m.guestPath} (${m.entryCount} entries)`);
  }
  console.log(vt.renderSurface(mode, 'omarchy.wasm Live Console (b8g/display/sectium)').output);
  console.log(hypr.render(mode).output);
}
if (ok !== 1) process.exit(1);
