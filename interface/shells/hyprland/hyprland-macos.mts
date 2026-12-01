/* SPDX-License-Identifier: BSD-3-Clause */
/**
 * interface/shells/hyprland/hyprland-macos.mts
 *
 * Hyprland -> macOS WindowServer / Quartz / Metal (`VK_EXT_metal_surface`) WDM binding.
 * Reuses unmodified `hyprland.conf` dotfiles via `createHyprlandShell()`, mapping:
 *   - `SUPER` -> macOS `Cmd` (`kCGEventFlagMaskCommand`, or `Option` via `superKey`)
 *   - Input grab -> `CGEventTap` (macOS equivalent of Windows `WH_KEYBOARD_LL`)
 *   - Hypervisor / GPU -> `Virtualization.framework` (`VZVirtioGraphicsDevice`) + `gfxstream` / `MoltenVK`
 */
import { createHyprlandShell } from './hyprland-shell.mts';
import type { B8gDesktopShell } from '../shell-core.mts';

export interface MacOsHyprlandOptions {
  readonly superKey?: 'Cmd' | 'Option';
  readonly wdmSurface?: 'CAMetalLayer' | 'VK_EXT_metal_surface';
}

export interface MacOsHyprlandShell extends B8gDesktopShell {
  readonly macHost: {
    readonly superKey: 'Cmd' | 'Option';
    readonly inputHook: 'CGEventTap';
    readonly wdmSurface: 'CAMetalLayer' | 'VK_EXT_metal_surface';
    readonly hypervisor: 'Virtualization.framework';
    readonly gpuCapset: 'CAPSET_GFXSTREAM';
  };
  dispatchMacKey(macCombo: string): string | null;
}

export function createHyprlandMacOsShell(
  hyprlandConf = '',
  opts: MacOsHyprlandOptions = {},
): MacOsHyprlandShell {
  const superKey = opts.superKey ?? 'Cmd';
  const wdmSurface = opts.wdmSurface ?? 'VK_EXT_metal_surface';
  const base = createHyprlandShell(hyprlandConf);
  base.state.configMeta['macos.superKey'] = superKey;
  base.state.configMeta['macos.wdmSurface'] = wdmSurface;
  base.state.configMeta['macos.inputHook'] = 'CGEventTap';
  base.state.configMeta['macos.hypervisor'] = 'Virtualization.framework';

  const dispatchMacKey = (macCombo: string): string | null => {
    const normalized = macCombo.replace(new RegExp(`^${superKey}\\+`, 'i'), 'SUPER+');
    return base.dispatchKey(normalized);
  };

  return {
    ...base,
    macHost: {
      superKey,
      inputHook: 'CGEventTap',
      wdmSurface,
      hypervisor: 'Virtualization.framework',
      gpuCapset: 'CAPSET_GFXSTREAM',
    },
    dispatchMacKey,
  };
}
