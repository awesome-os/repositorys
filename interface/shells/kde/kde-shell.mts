/* SPDX-License-Identifier: BSD-3-Clause */
/**
 * interface/shells/kde/kde-shell.mts
 *
 * KDE Plasma / KWin desktop implementation over `b8g/display/sectium`.
 * Ingests standard KDE INI configs (`kwinrc` / `kdeglobals` / `kglobalshortcutsrc`).
 */
import {
  renderShellSurface,
  type B8gDesktopShell,
  type ShellKeybinding,
  type ShellState,
} from '../shell-core.mts';
import type { DisplayModeName } from '../../display/sectium-display/display-tag.mts';

export function createKdeShell(iniConfig = ''): B8gDesktopShell {
  const state: ShellState = {
    concept: 'kde',
    theme: 'BreezeDark',
    layout: 'floating-panel',
    activeWorkspace: 1,
    keybindings: [],
    windows: [
      { id: 'kwin-1', title: 'Plasma Panel + KWin Surface', workspace: 1, appRef: 'b8g/display/sectium' },
    ],
    configMeta: { compositing: 'b8g-sectium' },
  };

  const loadConfig = (raw: string): ShellState => {
    let section = 'General';
    for (const line of raw.split(/\r?\n/)) {
      const t = line.trim();
      if (!t || t.startsWith('#') || t.startsWith(';')) continue;
      if (t.startsWith('[') && t.endsWith(']')) { section = t.slice(1, -1); continue; }
      const eq = t.indexOf('=');
      if (eq <= 0) continue;
      const k = t.slice(0, eq).trim();
      const v = t.slice(eq + 1).trim();
      state.configMeta[`${section}.${k}`] = v;
      if (k === 'ColorScheme' || k === 'LookAndFeelPackage') (state as { theme: string }).theme = v;
      if (section.toLowerCase().includes('shortcut')) {
        const combo = v.split(',')[0]?.trim() ?? v;
        (state.keybindings as ShellKeybinding[]).push({ combo, action: `kwin:${k}` });
      }
    }
    return state;
  };

  if (iniConfig) loadConfig(iniConfig);

  return {
    concept: 'kde',
    state,
    loadConfig,
    dispatchKey: (combo: string) =>
      state.keybindings.find((b) => b.combo.toLowerCase() === combo.toLowerCase())?.action ?? null,
    render: (mode: DisplayModeName = 'ansi256') => renderShellSurface(state, mode),
  };
}
