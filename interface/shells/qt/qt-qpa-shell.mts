/* SPDX-License-Identifier: BSD-3-Clause */
/**
 * interface/shells/qt/qt-qpa-shell.mts
 *
 * Qt Platform Abstraction (`QT_QPA_PLATFORM=b8g-sectium`) shell binding.
 * Ingests `qt6ct.conf` INI settings (`[Appearance]` style, icon_theme, font)
 * and maps Qt QWindow surfaces directly onto `<b8g-surface>` / `<b8g-viewport>`.
 */
import {
  renderShellSurface,
  type B8gDesktopShell,
  type ShellState,
} from '../shell-core.mts';
import type { DisplayModeName } from '../../display/sectium-display/display-tag.mts';

export function createQtQpaShell(qt6ctConfig = ''): B8gDesktopShell {
  const state: ShellState = {
    concept: 'qt-qpa',
    theme: 'Fusion',
    layout: 'qpa-window-tree',
    activeWorkspace: 1,
    keybindings: [{ combo: 'Alt+F4', action: 'qt:QWindow.close' }],
    windows: [
      { id: 'qwin-1', title: 'Qt QPA Surface (QT_QPA_PLATFORM=b8g-sectium)', workspace: 1, appRef: 'b8g/display/sectium' },
    ],
    configMeta: { QT_QPA_PLATFORM: 'b8g-sectium' },
  };

  const loadConfig = (raw: string): ShellState => {
    let section = 'Appearance';
    for (const line of raw.split(/\r?\n/)) {
      const t = line.trim();
      if (!t || t.startsWith('#')) continue;
      if (t.startsWith('[') && t.endsWith(']')) { section = t.slice(1, -1); continue; }
      const eq = t.indexOf('=');
      if (eq <= 0) continue;
      const k = t.slice(0, eq).trim();
      const v = t.slice(eq + 1).trim();
      state.configMeta[`${section}.${k}`] = v;
      if (k === 'style') (state as { theme: string }).theme = v;
    }
    return state;
  };

  if (qt6ctConfig) loadConfig(qt6ctConfig);

  return {
    concept: 'qt-qpa',
    state,
    loadConfig,
    dispatchKey: (combo: string) =>
      state.keybindings.find((b) => b.combo.toLowerCase() === combo.toLowerCase())?.action ?? null,
    render: (mode: DisplayModeName = 'ansi256') => renderShellSurface(state, mode),
  };
}
