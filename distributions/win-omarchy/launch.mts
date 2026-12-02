/* SPDX-License-Identifier: BSD-3-Clause */
/**
 * distributions/win-omarchy/launch.mts
 *
 * 1-command launcher for `distributions/win-omarchy/` — Real 1-to-1 Arch Linux
 * + Hyprland Omarchy 4.5.0 Desktop running cleanly from `.awesome-oci/` CAS.
 *
 * Usage:
 *   node distributions/win-omarchy/launch.mts --plan
 *   node distributions/win-omarchy/launch.mts --fetch
 *   node distributions/win-omarchy/launch.mts --boot [--share=.] [--ram=8192] [--cpus=8] [--fullscreen]
 */
import { dirOf, join, resolve, spawn } from '../../interface/stealify-lang/host-node.mts';

const HERE = dirOf(import.meta.url);
const ORACLE = resolve(HERE, '..', '..', 'interface', 'kernel', 'path-a-oracle.mts');
const passArgs = process.argv.slice(2);
const finalArgs = passArgs.length > 0 ? passArgs : ['--boot', '--share=.'];

const child = spawn(process.execPath, [ORACLE, ...finalArgs], { stdio: 'inherit' });
child.on('exit', (code) => process.exit(code ?? 0));
