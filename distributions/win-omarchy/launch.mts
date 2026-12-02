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
import { dirOf, resolve, spawn } from '../../interface/stealify-lang/host-node.mts';
import type { RunMainCaps, StealifyComponent } from '../../interface/stealify-lang/stealify-linker.mts';

const HERE = dirOf(import.meta.url);
const ORACLE = resolve(HERE, '..', '..', 'interface', 'kernel', 'path-a-oracle.mts');

export const winOmarchyComponent: StealifyComponent = {
  init: () => 1,
  readiness: () => 1,
  runMain(caps: RunMainCaps): number {
    const vols = caps.volumes.map((v) => `${v.guestPath}:${v.mode}`).join(', ');
    console.log(
      `[win-omarchy] lo-ready runMain(runtime=${caps.runtime}, linked=[${caps.linkedModules.join(', ')}], volumes=[${vols}])`,
    );
    return 0;
  },
  close: () => undefined,
};

const IS_MAIN = (process.argv[1] ?? '').replace(/\\/g, '/').endsWith('/win-omarchy/launch.mts');
if (IS_MAIN) {
  const passArgs = process.argv.slice(2);
  const finalArgs = passArgs.length > 0 ? passArgs : ['--boot', '--share=.'];
  const child = spawn(process.execPath, [ORACLE, ...finalArgs], { stdio: 'inherit' });
  child.on('exit', (code) => process.exit(code ?? 0));
}
