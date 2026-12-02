/* SPDX-License-Identifier: BSD-3-Clause */
/**
 * interface/stealify-lang/stack-resolver.mts
 *
 * Unified Bidirectional Specifier <-> BlastTriplet Stack Resolver.
 *
 * Maps human-readable stack & component specifiers (e.g. `awesome-os/lo@win64`,
 * `awesome-os/rolling-base`, `awesome-os/b8g-web-slab@linux-x64`) to exact
 * immutable `<abi12>.<ast12>.<src12>` BlastTriplet compositions — and reverse-
 * resolves any triplet or `<abi12>` prefix back to its human label, source, and
 * OCI CAS blob.
 *
 * Usage:
 *   node interface/stealify-lang/stack-resolver.mts --list
 *   node interface/stealify-lang/stack-resolver.mts --resolve awesome-os/lo@win64
 *   node interface/stealify-lang/stack-resolver.mts --reverse <triplet-or-prefix>
 *   node interface/stealify-lang/stack-resolver.mts --selftest
 */
import {
  dirOf,
  existsSync,
  join,
  readFileSync,
  resolve,
  sha512Hex,
} from './host-node.mts';
import { computeBlastTriplet, type BlastTriplet } from './blast-triplet.mts';
import { LO_BUILD_MANIFEST } from '../../compiler/lo-build/lo-build.manifest.mts';
import { resolveRollingBaseManifest } from '../../distributions/rolling-base/rolling-base.manifest.mts';

export interface ResolvedSpec {
  readonly label: string;
  readonly kind: 'stack' | 'module' | 'component';
  readonly triplet: string;
  readonly ociRef: string;
  readonly source: string;
  readonly casCached: boolean;
  readonly children?: readonly string[];
}

const OCI_REGISTRY = 'ghcr.io/awesome-os/awesome-oci';

const REPO_ROOT = resolve(dirOf(import.meta.url), '..', '..');
const CAS_TRIPLET_DIR = join(REPO_ROOT, '.awesome-oci', 'blobs', 'triplet');

function combine(triplets: readonly BlastTriplet[]): BlastTriplet {
  const abi = sha512Hex(triplets.map((t) => t.abi).join(':'));
  const ast = sha512Hex(triplets.map((t) => t.ast).join(':'));
  const src = sha512Hex(triplets.map((t) => t.src).join(':'));
  return { abi, ast, src, version: `${abi.slice(0, 12)}.${ast.slice(0, 12)}.${src.slice(0, 12)}` };
}

export async function buildStackGraph(): Promise<readonly ResolvedSpec[]> {
  const entries: ResolvedSpec[] = [];

  /* 1. 5-OS `lo` stacks & their modules */
  for (const t of LO_BUILD_MANIFEST.matrix5OS) {
    const childLabels: string[] = [];
    const triplets: BlastTriplet[] = [];

    for (const mod of t.modules) {
      const src = mod.emitC
        ? await mod.emitC()
        : (mod.srcs ?? []).map((s) => readFileSync(resolve(REPO_ROOT, s), 'utf8') as string).join('\n');
      const bt = computeBlastTriplet(src);
      triplets.push(bt);
      const label = `awesome-os/${mod.name}@${t.id}`;
      childLabels.push(`${label}=${bt.version}`);
      entries.push({
        label,
        kind: 'module',
        triplet: bt.version,
        ociRef: `${OCI_REGISTRY}:${bt.version}`,
        source: mod.emitC ? `emitC:${mod.name}` : (mod.srcs ?? []).join(','),
        casCached: existsSync(join(CAS_TRIPLET_DIR, t.id, `${bt.version}${t.libExt}`)),
      });
    }

    const hostBt = computeBlastTriplet(readFileSync(resolve(REPO_ROOT, t.hostSrc), 'utf8') as string);
    triplets.push(hostBt);
    const hostLabel = `awesome-os/lo-host@${t.id}`;
    childLabels.push(`${hostLabel}=${hostBt.version}`);
    entries.push({
      label: hostLabel,
      kind: 'module',
      triplet: hostBt.version,
      ociRef: `${OCI_REGISTRY}:${hostBt.version}`,
      source: t.hostSrc,
      casCached: existsSync(join(CAS_TRIPLET_DIR, t.id, `${hostBt.version}${t.exeExt}`)),
    });

    const stackBt = combine(triplets);
    entries.push({
      label: `awesome-os/lo@${t.id}`,
      kind: 'stack',
      triplet: stackBt.version,
      ociRef: `${OCI_REGISTRY}:${stackBt.version}`,
      source: 'compiler/lo-build/lo-build.manifest.mts',
      casCached: childLabels.every((_, idx) => entries[entries.length - childLabels.length + idx].casCached),
      children: childLabels,
    });
  }

  /* 2. Rolling-Base distribution stack & components */
  const rb = resolveRollingBaseManifest();
  const rbChildren: string[] = [];
  for (const c of rb.components) {
    const label = `awesome-os/rolling-base/${c.id}`;
    rbChildren.push(`${label}=${c.triplet}`);
    entries.push({
      label,
      kind: 'component',
      triplet: c.triplet,
      ociRef: `${OCI_REGISTRY}:${c.triplet}`,
      source: c.source,
      casCached: existsSync(resolve(REPO_ROOT, c.artifact)),
    });
  }
  entries.push({
    label: 'awesome-os/rolling-base',
    kind: 'stack',
    triplet: rb.version,
    ociRef: `${OCI_REGISTRY}:${rb.version}`,
    source: 'distributions/rolling-base/rolling-base.manifest.mts',
    casCached: false,
    children: rbChildren,
  });

  return entries;
}

export async function resolveByLabel(label: string): Promise<ResolvedSpec | null> {
  const graph = await buildStackGraph();
  return graph.find((e) => e.label === label) ?? null;
}

export async function reverseResolve(hashPrefix: string): Promise<readonly ResolvedSpec[]> {
  const q = hashPrefix.trim().toLowerCase();
  const graph = await buildStackGraph();
  return graph.filter((e) => e.triplet.toLowerCase().includes(q));
}

const IS_MAIN =
  typeof process !== 'undefined' &&
  Array.isArray(process.argv) &&
  (process.argv[1] ?? '').replace(/\\/g, '/').endsWith('/stack-resolver.mts');

if (IS_MAIN) {
  const args = process.argv.slice(2);
  if (args.includes('--selftest')) {
    const winStack = await resolveByLabel('awesome-os/lo@win64');
    const rbStack = await resolveByLabel('awesome-os/rolling-base');
    if (!winStack || !rbStack) throw new Error('Expected win64 and rolling-base stacks to resolve');
    const rev = await reverseResolve(winStack.triplet.slice(0, 12));
    if (!rev.some((r) => r.label === 'awesome-os/lo@win64')) {
      throw new Error('Reverse lookup failed for awesome-os/lo@win64');
    }
    console.log(
      `[stack-resolver.mts] PASS: awesome-os/lo@win64=${winStack.triplet} ` +
      `awesome-os/rolling-base=${rbStack.triplet} (reverse=${rev.length} match)`,
    );
  } else if (args.includes('--list')) {
    const graph = await buildStackGraph();
    for (const e of graph.filter((x) => x.kind === 'stack')) {
      console.log(`${e.label.padEnd(28)} ${e.triplet}  cas=${e.casCached ? 'HIT' : 'COLD'}  (${e.children?.length ?? 0} units)`);
    }
  } else if (args[0] === '--resolve' && args[1]) {
    const hit = await resolveByLabel(args[1]);
    console.log(JSON.stringify(hit, null, 2));
  } else if (args[0] === '--reverse' && args[1]) {
    const hits = await reverseResolve(args[1]);
    console.log(JSON.stringify(hits, null, 2));
  }
}
