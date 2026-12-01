/* SPDX-License-Identifier: BSD-3-Clause */
/**
 * interface/shells/hyprland/hyprland-shell.mts
 *
 * Hyprland -> WDM / `b8g/display/sectium` binding.
 * Reuses existing `hyprland.conf` directives (`bind =`, `gaps_in`, `gaps_out`,
 * `border_size`, `monitor =`) directly over our unified display & VMM stack.
 */
import {
  renderShellSurface,
  type B8gDesktopShell,
  type ShellKeybinding,
  type ShellState,
} from '../shell-core.mts';
import type { DisplayModeName } from '../../display/sectium-display/display-tag.mts';

export function createHyprlandShell(initialConfig = ''): B8gDesktopShell {
  const state: ShellState = {
    concept: 'hyprland',
    theme: 'omarchy-dark',
    layout: 'tiling',
    activeWorkspace: 1,
    keybindings: [],
    windows: [
      { id: 'win-1', title: 'Terminal (vt-bridge)', workspace: 1, appRef: 'b8g/display/sectium' },
    ],
    configMeta: { gaps_in: '5', gaps_out: '10', border_size: '2' },
  };

  const loadConfig = (raw: string): ShellState => {
    for (const line of raw.split(/\r?\n/)) {
      const clean = line.replace(/#.*$/, '').trim();
      if (!clean) continue;
      if (clean.startsWith('bind')) {
        const rhs = clean.slice(clean.indexOf('=') + 1).trim();
        const parts = rhs.split(',').map((p) => p.trim());
        if (parts.length >= 3) {
          const combo = `${parts[0]}+${parts[1]}`.replace(/^\+/, '');
          const action = parts.slice(2).join(' ');
          (state.keybindings as ShellKeybinding[]).push({ combo, action });
        }
      } else if (clean.includes('=')) {
        const [k, v] = clean.split('=').map((s) => s.trim());
        if (k && v) state.configMeta[k] = v;
      }
    }
    return state;
  };

  if (initialConfig) loadConfig(initialConfig);

  return {
    concept: 'hyprland',
    state,
    loadConfig,
    dispatchKey: (combo: string) =>
      state.keybindings.find((b) => b.combo.toLowerCase() === combo.toLowerCase())?.action ?? null,
    render: (mode: DisplayModeName = 'ansi256') => renderShellSurface(state, mode),
  };
}
