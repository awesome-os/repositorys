/* SPDX-License-Identifier: BSD-3-Clause */
/**
 * interface/stealify-lang/global-env.mts
 *
 * Stripped-down `globalThis` StealifyLang runtime surface — replaces raw
 * terminal / shell bridges with direct declarative `display\`<b8g-*>\`` and
 * `b8gPrint(...)` primitives. Zero `node:*` imports.
 */
import {
  createMetaDisplay,
  type DisplayModeName,
  type MetaDisplaySession,
  type RenderedDisplay,
} from '../display/sectium-display/display-tag.mts';
import {
  composeCapabilities,
  type B8gCapabilityBundle,
} from './capability-matrix.mts';

export interface StealifyGlobalEnv {
  readonly session: MetaDisplaySession;
  readonly caps: B8gCapabilityBundle;
  readonly display: (strings: TemplateStringsArray, ...values: unknown[]) => RenderedDisplay;
  readonly b8gPrint: (msg: string) => void;
}

export function installStealifyGlobal(
  hostMaxMode: DisplayModeName = 'vmm-virtio',
  sink: (text: string) => void = (t) => console.log(t),
  capOverrides: Partial<B8gCapabilityBundle> = {},
): StealifyGlobalEnv {
  const session = createMetaDisplay(hostMaxMode);
  const caps = composeCapabilities({
    display: { hostMaxMode, present: (f) => sink(f.output) },
    ...capOverrides,
  });
  const env: StealifyGlobalEnv = {
    session,
    caps,
    display: (s, ...v) => session.render(s, ...v),
    b8gPrint: (msg) => sink(msg),
  };
  const g = globalThis as Record<string, unknown>;
  g.display = env.display;
  g.b8gPrint = env.b8gPrint;
  g.b8gDisplaySession = session;
  g.b8gCaps = caps;
  return env;
}
