/* SPDX-License-Identifier: BSD-3-Clause */
/**
 * compiler/v8-incremental/v8-upstream-ingest.mts
 *
 * Realtime Upstream `v8/v8` (`chromium.googlesource.com`) Zero-Clone Ingestor
 * & BlastTriplet Incremental `libv8_monolith` Tracker.
 *
 * Streams `include/v8-version.h` + `BUILD.gn` directly via `b8g-si-ingest.mts`
 * (zero 4 GB git clone), parses the live upstream V8 version and `v8_libbase` /
 * `v8_libplatform` / `v8_base_without_compiler` `.cc`/`.h` source lists, and
 * tracks each translation unit by its `<abi12>.<ast12>.<src12>` BlastTriplet
 * in `.awesome-oci/blobs/sha512/`.
 *
 * Usage:
 *   node compiler/v8-incremental/v8-upstream-ingest.mts --selftest
 *   node compiler/v8-incremental/v8-upstream-ingest.mts --plan [--ref=main]
 *   node compiler/v8-incremental/v8-upstream-ingest.mts --ingest-sample [--count=5] [--ref=main]
 */
import {
  dirOf,
  join,
  mkdirSync,
  readFileSync,
  resolve,
  resolveOciRoot,
  sha512Hex,
  writeFileSync,
} from '../../interface/stealify-lang/host-node.mts';
import { siIngest, siLookup } from '../../interface/stealify-lang/b8g-si-ingest.mts';

export interface V8UpstreamPlan {
  readonly ref: string;
  readonly v8Version: string;
  readonly versionTriplet: string;
  readonly buildGnTriplet: string;
  readonly totalCcFiles: number;
  readonly totalHFiles: number;
  readonly sampleUnits: readonly string[];
  readonly planTriplet: string;
}

const REPO_ROOT = resolve(dirOf(import.meta.url), '..', '..');
const PLAN_OUT = join(resolveOciRoot(REPO_ROOT), 'index', 'v8-upstream-plan.json');

export function parseV8VersionHeader(headerText: string): string {
  const get = (macro: string): string => {
    const m = new RegExp(`#define\\s+${macro}\\s+(\\d+)`).exec(headerText);
    return m ? m[1] : '0';
  };
  return `${get('V8_MAJOR_VERSION')}.${get('V8_MINOR_VERSION')}.${get('V8_BUILD_NUMBER')}.${get('V8_PATCH_LEVEL')}`;
}

export function extractBuildGnSources(buildGnText: string): { cc: string[]; h: string[] } {
  const ccSet = new Set<string>();
  const hSet = new Set<string>();
  const re = /"((?:src|include)\/[A-Za-z0-9_./-]+\.(?:cc|h))"/g;
  let m: RegExpExecArray | null;
  while ((m = re.exec(buildGnText)) !== null) {
    const p = m[1];
    if (p.endsWith('.cc')) ccSet.add(p);
    else if (p.endsWith('.h')) hSet.add(p);
  }
  return { cc: [...ccSet].sort(), h: [...hSet].sort() };
}

export async function planUpstreamV8(ref = 'main'): Promise<V8UpstreamPlan> {
  const verRec = await siIngest(`googlesource://chromium/v8/v8@${ref}/include/v8-version.h`);
  const gnRec = await siIngest(`googlesource://chromium/v8/v8@${ref}/BUILD.gn`);

  const verText = new TextDecoder().decode(siLookup(verRec.uri)!.bytes);
  const gnText = new TextDecoder().decode(siLookup(gnRec.uri)!.bytes);

  const v8Version = parseV8VersionHeader(verText);
  const { cc, h } = extractBuildGnSources(gnText);

  const abi = sha512Hex(`${verRec.triplet.slice(0, 12)}:${gnRec.triplet.slice(0, 12)}`);
  const ast = sha512Hex(`${cc.length}:${h.length}:${v8Version}`);
  const src = sha512Hex(`${verRec.sha512}:${gnRec.sha512}`);
  const planTriplet = `${abi.slice(0, 12)}.${ast.slice(0, 12)}.${src.slice(0, 12)}`;

  const plan: V8UpstreamPlan = {
    ref,
    v8Version,
    versionTriplet: verRec.triplet,
    buildGnTriplet: gnRec.triplet,
    totalCcFiles: cc.length,
    totalHFiles: h.length,
    sampleUnits: [
      ...h.filter((f) => f.startsWith('include/v8-')).slice(0, 3),
      ...cc.filter((f) => f.startsWith('src/base/')).slice(0, 5),
    ],
    planTriplet,
  };

  mkdirSync(resolve(PLAN_OUT, '..'), { recursive: true });
  writeFileSync(PLAN_OUT, JSON.stringify(plan, null, 2) + '\n', 'utf8');
  return plan;
}

const IS_MAIN =
  typeof process !== 'undefined' &&
  Array.isArray(process.argv) &&
  (process.argv[1] ?? '').replace(/\\/g, '/').endsWith('/v8-upstream-ingest.mts');

if (IS_MAIN) {
  const args = process.argv.slice(2);
  const ref = args.find((a) => a.startsWith('--ref='))?.slice(6) ?? 'main';

  if (args.includes('--selftest')) {
    const sampleH = '#define V8_MAJOR_VERSION 13\n#define V8_MINOR_VERSION 4\n#define V8_BUILD_NUMBER 114\n#define V8_PATCH_LEVEL 2\n';
    const sampleGn = 'sources = [\n  "include/v8-version.h",\n  "src/base/bits.h",\n  "src/base/bits.cc",\n]\n';
    const v = parseV8VersionHeader(sampleH);
    const s = extractBuildGnSources(sampleGn);
    if (v !== '13.4.114.2' || s.cc.length !== 1 || s.h.length !== 2) {
      throw new Error(`v8-upstream-ingest selftest mismatch: v=${v} cc=${s.cc.length} h=${s.h.length}`);
    }
    console.log(`[v8-upstream-ingest.mts] PASS: parser verified (v=${v}, cc=${s.cc.length}, h=${s.h.length})`);
  } else if (args.includes('--plan') || args.includes('--ingest-sample')) {
    const plan = await planUpstreamV8(ref);
    console.log(
      `[v8-upstream] V8 ${plan.v8Version} (ref=${plan.ref}) | planTriplet=${plan.planTriplet}\n` +
      `  BUILD.gn   : ${plan.buildGnTriplet} (${plan.totalCcFiles} .cc + ${plan.totalHFiles} .h tracked TUs)\n` +
      `  v8-version : ${plan.versionTriplet}`,
    );
    if (args.includes('--ingest-sample')) {
      const count = Number(args.find((a) => a.startsWith('--count='))?.slice(8) ?? 4);
      for (const unit of plan.sampleUnits.slice(0, count)) {
        const r = await siIngest(`googlesource://chromium/v8/v8@${ref}/${unit}`);
        console.log(`  [${r.status.padEnd(9)}] ${unit.padEnd(36)} ${r.triplet} (${r.bytes} B, ${r.elapsedMs.toFixed(1)} ms)`);
      }
    }
  }
}
