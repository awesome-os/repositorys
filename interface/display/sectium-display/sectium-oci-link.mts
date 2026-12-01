/* SPDX-License-Identifier: BSD-3-Clause */
/**
 * interface/display/sectium-display/sectium-oci-link.mts
 *
 * Resolves the `sectium/display-win64` volume from the central `.awesome-oci/`
 * CAS (works in both `--index-only` and materialized-blobs modes) and verifies
 * the core host-to-display shared runtime libraries by SHA-512 manifest entry.
 *
 * Usage:
 *   node interface/display/sectium-display/sectium-oci-link.mts [--ref sectium/display-win64]
 */
import {
  loadCentralIndex,
  readCasBlob,
  refOf,
  resolveCentralCas,
} from '../../../compiler/oci/oci-core.mts';

interface OciLayer {
  readonly digest: string;
  readonly size: number;
  readonly annotations?: Record<string, string>;
}

interface OciManifest {
  readonly artifactType?: string;
  readonly layers: OciLayer[];
  readonly annotations?: Record<string, string>;
}

const CORE_LIBS = [
  'chrome.dll',
  'blink_core.dll',
  'v8.dll',
  'content.dll',
  'skia.dll',
  'dxcompiler.dll',
  'resources.pak',
] as const;

const refIdx = process.argv.indexOf('--ref');
const targetRef = refIdx >= 0 && refIdx + 1 < process.argv.length
  ? process.argv[refIdx + 1]
  : 'sectium/display-win64';

const cas = resolveCentralCas(process.argv);
const idx = loadCentralIndex(cas);
const desc = idx.manifests.find((m) => refOf(m) === targetRef);
if (!desc) {
  console.error(`[sectium-display] FAIL: ref '${targetRef}' not found in ${cas}`);
  process.exit(1);
}

const raw = readCasBlob(cas, desc.digest);
if (!raw) {
  console.error(`[sectium-display] FAIL: manifest blob missing for ${desc.digest}`);
  process.exit(1);
}

const manifest = JSON.parse(new TextDecoder('utf-8').decode(raw)) as OciManifest;
const mode = manifest.annotations?.['app.b8g.cas.materialized'] ?? 'unknown';
const byTitle = new Map<string, OciLayer>();
for (const l of manifest.layers) {
  const title = l.annotations?.['org.opencontainers.image.title'];
  if (title) byTitle.set(title, l);
}

console.log(`[sectium-display] Linked OCI Ref : ${targetRef} (${mode})`);
console.log(`[sectium-display] Manifest SHA   : ${desc.digest.slice(0, 23)}... (${manifest.layers.length} total files)`);

let missing = 0;
for (const lib of CORE_LIBS) {
  const l = byTitle.get(lib);
  if (!l) {
    console.error(`  [MISSING] ${lib}`);
    missing++;
  } else {
    const mb = (l.size / (1024 * 1024)).toFixed(1).padStart(6);
    const kind = (l.annotations?.['app.b8g.kind'] ?? '?').padEnd(3);
    console.log(`  [ok] ${kind} ${mb} MB  ${l.digest.slice(0, 20)}...  ${lib}`);
  }
}

if (missing > 0) process.exit(1);
console.log(`[sectium-display] PASS: ${CORE_LIBS.length}/${CORE_LIBS.length} core host-to-display libraries resolved.`);
