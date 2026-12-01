/* SPDX-License-Identifier: BSD-3-Clause */
/**
 * interface/shells/gnome/gnome-shell.mts
 *
 * GNOME Shell / Mutter 1:1 desktop implementation over `b8g/display/sectium`.
 * Ingests standard `gsettings set <schema> <key> <value>` lines (compatible
 * with `distributions/omakub` configs) for theme, fonts, and WM keybindings.
 */
import {
  renderShellSurface,
  type B8gDesktopShell,
  type ShellKeybinding,
  type ShellState,
} from '../shell-core.mts';
import type { DisplayModeName } from '../../display/sectium-display/display-tag.mts';

export function createGnomeShell(gsettingsScript = ''): B8gDesktopShell {
  const state: ShellState = {
    concept: 'gnome',
    theme: 'Adwaita-dark',
    layout: 'dynamic-workspaces',
    activeWorkspace: 1,
    keybindings: [],
    windows: [
      { id: 'mutter-1', title: 'GNOME Overview / Top Bar', workspace: 1, appRef: 'b8g/display/sectium' },
    ],
    configMeta: { 'color-scheme': 'prefer-dark' },
  };

  const loadConfig = (raw: string): ShellState => {
    for (const line of raw.split(/\r?\n/)) {
      const m = line.trim().match(/^gsettings\s+set\s+(\S+)\s+(\S+)\s+(.+)$/);
      if (!m) continue;
      const [, schema, key, valRaw] = m;
      const val = valRaw.replace(/^['"]|['"]$/g, '').trim();
      state.configMeta[`${schema}:${key}`] = val;
      if (key === 'gtk-theme') (state as { theme: string }).theme = val;
      if (schema.includes('keybindings')) {
        const combo = val.replace(/[\[\]'"]/g, '').split(',')[0]?.trim() ?? val;
        (state.keybindings as ShellKeybinding[]).push({ combo, action: `gnome:${key}` });
      }
    }
    return state;
  };

  if (gsettingsScript) loadConfig(gsettingsScript);

  return {
    concept: 'gnome',
    state,
    loadConfig,
    dispatchKey: (combo: string) =>
      state.keybindings.find((b) => b.combo.toLowerCase() === combo.toLowerCase())?.action ?? null,
    render: (mode: DisplayModeName = 'ansi256') => renderShellSurface(state, mode),
  };
}
