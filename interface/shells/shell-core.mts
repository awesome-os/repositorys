/* SPDX-License-Identifier: BSD-3-Clause */
/**
 * interface/shells/shell-core.mts
 *
 * Unified zero-Node Desktop Shell / WDM Contract backed by `b8g/display/sectium`.
 * Every desktop concept (Hyprland, GNOME/Mutter, KDE/KWin, Qt QPA) parses its
 * existing native config files, binds keybindings to `B8G_SI_OP_STREAM_PULL`,
 * and projects windows onto the exact same declarative `<b8g-surface>` tree.
 */
import {
  createMetaDisplay,
  type DisplayModeName,
  type RenderedDisplay,
} from '../display/sectium-display/display-tag.mts';

export type ShellConceptId = 'hyprland' | 'gnome' | 'kde' | 'qt-qpa';

export interface ShellWindow {
  readonly id: string;
  readonly title: string;
  readonly workspace: number;
  readonly appRef: string;
}

export interface ShellKeybinding {
  readonly combo: string;
  readonly action: string;
}

export interface ShellState {
  readonly concept: ShellConceptId;
  readonly theme: string;
  readonly layout: 'tiling' | 'dynamic-workspaces' | 'floating-panel' | 'qpa-window-tree';
  readonly activeWorkspace: number;
  readonly keybindings: ShellKeybinding[];
  readonly windows: ShellWindow[];
  readonly configMeta: Record<string, string>;
}

export interface B8gDesktopShell {
  readonly concept: ShellConceptId;
  readonly state: ShellState;
  loadConfig(rawConfig: string): ShellState;
  dispatchKey(combo: string): string | null;
  render(hostMaxMode?: DisplayModeName): RenderedDisplay;
}

/** Render any ShellState uniformly across VT100, ANSI256, Kitty, Skia 2D, or VMM VirtIO. */
export function renderShellSurface(
  state: ShellState,
  hostMaxMode: DisplayModeName = 'ansi256',
): RenderedDisplay {
  const session = createMetaDisplay(hostMaxMode);
  const winMarkup = state.windows
    .map(
      (w) =>
        `<b8g-viewport id="${w.id}" backend="vmm-virtio" ref="${w.appRef}">${w.title} (ws:${w.workspace})</b8g-viewport>`,
    )
    .join('\n');
  const bindCount = state.keybindings.length;
  return session.render`
    <b8g-surface mode="${hostMaxMode}">
      <b8g-box title="${state.concept.toUpperCase()} Shell | theme=${state.theme} | layout=${state.layout}" width="64">
        <b8g-text bold>Workspace ${state.activeWorkspace} · ${state.windows.length} window(s) · ${bindCount} keybind(s)</b8g-text>
        ${winMarkup}
      </b8g-box>
    </b8g-surface>
  `;
}
