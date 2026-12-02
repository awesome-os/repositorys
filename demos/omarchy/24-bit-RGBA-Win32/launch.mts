/* SPDX-License-Identifier: BSD-3-Clause */
/**
 * demos/omarchy/24-bit-RGBA-Win32/launch.mts
 *
 * Tech Preview Launcher for the Omarchy Team:
 * Boots the Omarchy Concept Window Manager running in the terminal / freestanding
 * 24-bit RGBA Win32 + Kitty Graphics APC framebuffer (`0.78 ms` kernel / `8.7 ms` desktop).
 *
 * Usage:
 *   node demos/omarchy/24-bit-RGBA-Win32/launch.mts [--display=win32|kitty|headless]
 */
import { dirOf, resolve, spawn } from '../../../interface/stealify-lang/host-node.mts';

const HERE = dirOf(import.meta.url);
const REPO_ROOT = resolve(HERE, '..', '..', '..');
const RUNNER = resolve(REPO_ROOT, 'interface', 'kernel', 'b8g-vm-runner.mts');
const WASM = resolve(REPO_ROOT, 'compiler', 'out', 'boot', 'omarchy.wasm');
const extra = process.argv.slice(2);

const child = spawn(
  process.execPath,
  [RUNNER, '--volume=.:/home/omarchy/Projects', ...extra, WASM],
  { stdio: 'inherit' },
);
child.on('exit', (code) => process.exit(code ?? 0));
