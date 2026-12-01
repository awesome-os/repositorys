/* SPDX-License-Identifier: BSD-3-Clause */
/**
 * interface/display/sectium-display/htmlb8g.mts
 *
 * HTMLB8G — HTMX-inspired hypermedia attributes (`b8g-cas`, `b8g-trigger`,
 * `b8g-target`, `b8g-swap`) over AwesomeOs's central `.awesome-oci/` CAS &
 * `B8G-SI` (zero HTTP / B8G016 compliant).
 *
 * Works identically on Terminal (`vt100`/`ansi256`/`kitty`) and Browser Context
 * (`skia2d`/`vmm-virtio`).
 */
import {
  createMetaDisplay,
  type B8gNode,
  type DisplayModeName,
  type RenderedDisplay,
} from './display-tag.mts';
import { DENIED_PROC, type B8gProcAdapter } from '../../stealify-lang/capability-matrix.mts';

export interface HtmlB8gResolved {
  readonly ref: string;
  readonly digest: string;
  readonly artifactType: string;
  readonly summary: string;
  readonly rows?: readonly Record<string, string>[];
}

export type HtmlB8gCasResolver = (refOrDigest: string) => Promise<HtmlB8gResolved | null>;

function walkNodes(nodes: B8gNode[], visit: (n: B8gNode) => void): void {
  for (const n of nodes) {
    visit(n);
    walkNodes(n.children, visit);
  }
}

function findById(nodes: B8gNode[], id: string): B8gNode | null {
  for (const n of nodes) {
    if (n.attrs.id === id) return n;
    const hit = findById(n.children, id);
    if (hit) return hit;
  }
  return null;
}

function serializeTree(nodes: B8gNode[]): string {
  const ser = (n: B8gNode): string => {
    const attrs = Object.entries(n.attrs)
      .map(([k, v]) => (v === 'true' ? k : `${k}="${v}"`))
      .join(' ');
    const open = attrs ? `<${n.tag} ${attrs}>` : `<${n.tag}>`;
    const inner = n.children.length ? n.children.map(ser).join('\n') : n.text;
    return `${open}${inner}</${n.tag}>`;
  };
  return nodes.map(ser).join('\n');
}

/**
 * Hydrate all `b8g-cas="..."` elements (with `b8g-trigger="load"` or default)
 * using the provided CAS/OCI resolver and re-render across any display mode.
 */
const attrOf = (n: B8gNode, key: string): string | undefined =>
  n.attrs[`oci-${key}`] ?? n.attrs[`b8g-${key}`];

const normTag = (tag: string): string => tag.replace(/^(html|oci)-/, 'b8g-');

export async function hydrateHtmlB8g(
  markup: string,
  resolveCas: HtmlB8gCasResolver,
  hostMaxMode: DisplayModeName = 'ansi256',
  proc: B8gProcAdapter = DENIED_PROC,
): Promise<{ rendered: RenderedDisplay; hydratedCount: number }> {
  const session = createMetaDisplay(hostMaxMode);
  const initial = session.render`${markup}`;
  const loaders: B8gNode[] = [];
  walkNodes(initial.tree, (n) => {
    const trigger = attrOf(n, 'trigger') ?? 'load';
    const nt = normTag(n.tag);
    const isLoader =
      Boolean(attrOf(n, 'cas')) ||
      (nt === 'b8g-table' && Boolean(attrOf(n, 'ref'))) ||
      (nt === 'b8g-box' && Boolean(attrOf(n, 'ref'))) ||
      (nt === 'b8g-launch' && Boolean(attrOf(n, 'boot') || attrOf(n, 'ref'))) ||
      (nt === 'b8g-run' && Boolean(attrOf(n, 'ref')));
    if (isLoader && trigger === 'load') loaders.push(n);
  });

  let hydratedCount = 0;
  for (const node of loaders) {
    const nt = normTag(node.tag);
    const targetSel = attrOf(node, 'target');
    const swap = attrOf(node, 'swap') ?? 'inner';
    const target =
      targetSel && targetSel.startsWith('#')
        ? (findById(initial.tree, targetSel.slice(1)) ?? node)
        : node;

    if (nt === 'b8g-run' && attrOf(node, 'ref')) {
      const [refOnly, fnPart] = (attrOf(node, 'ref') ?? '').split('#');
      const fnName = fnPart || 'main';
      const argsStr = attrOf(node, 'args');
      const args = argsStr ? argsStr.split(/\s+/).filter(Boolean) : [];
      target.children.length = 0;
      (target as { text: string }).text = '';
      const resolved = await resolveCas(refOnly);
      if (!resolved) {
        target.children.push({ tag: 'oci-text', attrs: {}, text: `[OCI-MISS] ${refOnly}`, children: [] });
        continue;
      }
      if (resolved.artifactType === 'application/vnd.b8g.volume.v1') {
        target.children.push({
          tag: 'oci-text',
          attrs: { 'data-oci-denied': 'passive-volume' },
          text: `[DENY] ${refOnly} is passive volume.v1 — refusing RunMain`,
          children: [],
        });
        continue;
      }
      try {
        const res = await proc.spawn(refOnly, [fnName, ...args]);
        const outText = new TextDecoder('utf-8').decode(res.stdout).trim();
        target.children.push({
          tag: 'oci-text',
          attrs: { 'data-oci-run': `${refOnly}#${fnName}`, 'data-oci-exit': String(res.exitCode) },
          text: `${refOnly}#${fnName}(${args.join(', ')}) => ${outText}`,
          children: [],
        });
        hydratedCount++;
      } catch (err) {
        target.children.push({
          tag: 'oci-text',
          attrs: { 'data-oci-denied': 'true' },
          text: `[RUN-DENIED] ${(err as Error).message}`,
          children: [],
        });
      }
      continue;
    }

    if (nt === 'b8g-launch' && (attrOf(node, 'boot') || attrOf(node, 'ref'))) {
      const unit = attrOf(node, 'boot') ?? attrOf(node, 'ref') ?? '';
      const argsStr = attrOf(node, 'args');
      const args = argsStr ? argsStr.split(/\s+/).filter(Boolean) : [];
      target.children.length = 0;
      (target as { text: string }).text = '';
      try {
        const res = await proc.spawn(unit, args);
        const outText = new TextDecoder('utf-8').decode(res.stdout).trim();
        for (const line of outText.split(/\r?\n/)) {
          if (!line.trim()) continue;
          target.children.push({
            tag: 'oci-text',
            attrs: { 'data-oci-exit': String(res.exitCode) },
            text: line.trim(),
            children: [],
          });
        }
        hydratedCount++;
      } catch (err) {
        target.children.push({
          tag: 'oci-text',
          attrs: { 'data-oci-denied': 'true' },
          text: `[LAUNCH-DENIED] ${(err as Error).message}`,
          children: [],
        });
      }
      continue;
    }

    const ref = attrOf(node, 'ref') ?? attrOf(node, 'cas') ?? '';

    const resolved = await resolveCas(ref);
    const colsAttr = attrOf(node, 'cols');
    const limit = Number(attrOf(node, 'limit') ?? 10);

    if (nt === 'b8g-table' && resolved?.rows && resolved.rows.length > 0) {
      const cols = colsAttr
        ? colsAttr.split(',').map((c) => c.trim()).filter(Boolean)
        : Object.keys(resolved.rows[0]);
      const slice = resolved.rows.slice(0, Math.max(1, limit));
      const isBrowser = hostMaxMode === 'skia2d' || hostMaxMode === 'vmm-virtio';
      target.children.length = 0;
      (target as { text: string }).text = '';

      if (isBrowser) {
        const thead: B8gNode = {
          tag: 'thead',
          attrs: {},
          text: '',
          children: [{
            tag: 'tr',
            attrs: {},
            text: '',
            children: cols.map((c) => ({ tag: 'th', attrs: {}, text: c, children: [] })),
          }],
        };
        const tbody: B8gNode = {
          tag: 'tbody',
          attrs: {},
          text: '',
          children: slice.map((r) => ({
            tag: 'tr',
            attrs: {},
            text: '',
            children: cols.map((c) => ({ tag: 'td', attrs: {}, text: r[c] ?? '', children: [] })),
          })),
        };
        target.children.push({ tag: 'table', attrs: { 'data-b8g-cas': ref }, text: '', children: [thead, tbody] });
      } else {
        const widths = cols.map((c) =>
          Math.max(c.length, ...slice.map((r) => (r[c] ?? '').length)),
        );
        const fmt = (vals: string[]): string =>
          vals.map((v, i) => v.padEnd(widths[i])).join('  ');
        target.children.push({ tag: 'b8g-text', attrs: { bold: 'true' }, text: fmt(cols.map((c) => c.toUpperCase())), children: [] });
        target.children.push({ tag: 'b8g-text', attrs: {}, text: widths.map((w) => '-'.repeat(w)).join('  '), children: [] });
        for (const r of slice) {
          target.children.push({ tag: 'b8g-text', attrs: {}, text: fmt(cols.map((c) => r[c] ?? '')), children: [] });
        }
      }
      hydratedCount++;
      continue;
    }

    const label = resolved
      ? `${resolved.ref} [${resolved.artifactType}] ${resolved.digest.slice(0, 19)}... (${resolved.summary})`
      : `[CAS-MISS] ${ref}`;

    const injected: B8gNode = {
      tag: 'b8g-text',
      attrs: { 'data-b8g-hydrated': ref },
      text: label,
      children: [],
    };

    if (swap === 'append') {
      target.children.push(injected);
    } else {
      target.children.length = 0;
      (target as { text: string }).text = '';
      target.children.push(injected);
    }
    if (resolved) hydratedCount++;
  }

  const hydratedMarkup = serializeTree(initial.tree);
  return {
    rendered: session.render`${hydratedMarkup}`,
    hydratedCount,
  };
}
