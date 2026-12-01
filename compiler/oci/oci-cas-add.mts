/* SPDX-License-Identifier: BSD-3-Clause */
/**
 * compiler/b8g-build/oci-cas-add.mts
 *
 * Rolling OCI 1.1 Central CAS Migration & Outer-Manifest Linker (`b8g-build add`).
 *
 * Ingests existing per-subdirectory `.awesome-oci` units into the single central
 * `<repo>/.awesome-oci/` OCI 1.1 Image Layout:
 *   - Verifies every blob's SHA-512 / SHA-256 digest before ingest (fail closed)
 *   - Deduplicates blobs into `<central>/blobs/<alg>/<digest>`
 *   - Stores each unit's `manifest.json` as a content-addressed blob
 *   - Links every unit into the central outer `<central>/index.json`
 *     (`application/vnd.oci.image.index.v1+json`) with `ref.name` + `app.b8g.source.path`
 *   - Non-destructive by default (safe rolling migration)
 *
 * Usage:
 *   node compiler/b8g-build/oci-cas-add.mts --scan [--dry-run]
 *   node compiler/b8g-build/oci-cas-add.mts --add <unit-dir> [--cas <central-dir>]
 *   node compiler/b8g-build/oci-cas-add.mts --verify
 */
import {
  createHash,
  dirOf,
  existsSync,
  join,
  mkdirSync,
  readdirSync,
  readFileSync,
  resolve,
  sha512Hex,
  writeFileSync,
} from '../../interface/stealify-lang/host-node.mts';

interface OciDescriptor {
  mediaType: string;
  digest: string;
  size: number;
  annotations?: Record<string, string>;
}

interface OciIndex {
  schemaVersion: 2;
  mediaType: 'application/vnd.oci.image.index.v1+json';
  manifests: OciDescriptor[];
  annotations?: Record<string, string>;
}

const HERE = dirOf(import.meta.url);
const REPO_ROOT = resolve(HERE, '..', '..');

function argVal(flag: string): string | undefined {
  const i = process.argv.indexOf(flag);
  return i >= 0 && i + 1 < process.argv.length ? process.argv[i + 1] : undefined;
}

const CENTRAL_CAS = resolve(argVal('--cas') ?? join(REPO_ROOT, '.awesome-oci'));
const DRY_RUN = process.argv.includes('--dry-run');
const DO_SCAN = process.argv.includes('--scan');
const DO_VERIFY = process.argv.includes('--verify');
const SKIP_CORRUPT = process.argv.includes('--skip-corrupt');
const ADD_DIR = argVal('--add');

function hashHex(alg: 'sha512' | 'sha256', data: Uint8Array): string {
  return createHash(alg).update(data).digest('hex');
}

/** Recursively find all OCI unit directories containing `manifest.json` (skipping central CAS). */
function findOciUnits(dir: string, out: string[]): void {
  if (!existsSync(dir)) return;
  if (resolve(dir) === CENTRAL_CAS) return;
  const entries = readdirSync(dir, { withFileTypes: true }) as unknown as {
    name: string;
    isDirectory(): boolean;
    isFile(): boolean;
  }[];
  let hasManifest = false;
  for (const e of entries) {
    if (e.isFile() && e.name === 'manifest.json') hasManifest = true;
  }
  if (hasManifest) {
    out.push(dir);
    return;
  }
  for (const e of entries) {
    if (!e.isDirectory()) continue;
    if (e.name === '.git' || e.name === 'node_modules' || e.name === 'distributions' || e.name === 'out') {
      continue;
    }
    findOciUnits(join(dir, e.name), out);
  }
}

function loadOrInitIndex(): OciIndex {
  const idxPath = join(CENTRAL_CAS, 'index.json');
  if (existsSync(idxPath)) {
    return JSON.parse(readFileSync(idxPath, 'utf8') as string) as OciIndex;
  }
  return {
    schemaVersion: 2,
    mediaType: 'application/vnd.oci.image.index.v1+json',
    manifests: [],
    annotations: {
      'app.b8g.cas.role': 'central-monorepo-registry',
    },
  };
}

function ingestUnit(
  unitDir: string,
  index: OciIndex,
  stats: { units: number; blobsAdded: number; blobsDeduped: number; bytesSaved: number },
): void {
  const manifestPath = join(unitDir, 'manifest.json');
  if (!existsSync(manifestPath)) {
    throw new Error(`Missing manifest.json in ${unitDir}`);
  }
  const manifestRaw = readFileSync(manifestPath) as Uint8Array;
  const manifestJson = JSON.parse(Buffer.from(manifestRaw).toString('utf8')) as {
    mediaType?: string;
    artifactType?: string;
    annotations?: Record<string, string>;
  };

  /* 1. Ingest & digest-verify all blobs under blobs/{sha512,sha256} */
  for (const alg of ['sha512', 'sha256'] as const) {
    const srcAlgDir = join(unitDir, 'blobs', alg);
    if (!existsSync(srcAlgDir)) continue;
    const dstAlgDir = join(CENTRAL_CAS, 'blobs', alg);
    if (!DRY_RUN) mkdirSync(dstAlgDir, { recursive: true });
    const files = readdirSync(srcAlgDir) as string[];
    for (const digestName of files) {
      const srcFile = join(srcAlgDir, digestName);
      const data = readFileSync(srcFile) as Uint8Array;
      const actual = hashHex(alg, data);
      if (actual !== digestName) {
        throw new Error(`Digest mismatch in ${srcFile}: expected ${digestName}, got ${actual}`);
      }
      const dstFile = join(dstAlgDir, digestName);
      if (existsSync(dstFile)) {
        stats.blobsDeduped++;
        stats.bytesSaved += data.length;
      } else {
        if (!DRY_RUN) writeFileSync(dstFile, data);
        stats.blobsAdded++;
      }
    }
  }

  /* 2. Store manifest.json itself as a content-addressed sha512 blob */
  const manifestDigest = sha512Hex(manifestRaw);
  const dstSha512 = join(CENTRAL_CAS, 'blobs', 'sha512');
  const dstManifestBlob = join(dstSha512, manifestDigest);
  if (!DRY_RUN) {
    mkdirSync(dstSha512, { recursive: true });
    if (!existsSync(dstManifestBlob)) writeFileSync(dstManifestBlob, manifestRaw);
  }

  /* 3. Upsert descriptor in the central outer OCI 1.1 index.json */
  const relPath = resolve(unitDir).slice(REPO_ROOT.length + 1).replace(/\\/g, '/');
  const refName = relPath.replace(/\.awesome-oci\//g, '').replace(/\/oci$/, '');
  const desc: OciDescriptor = {
    mediaType: manifestJson.mediaType ?? 'application/vnd.oci.image.manifest.v1+json',
    digest: `sha512:${manifestDigest}`,
    size: manifestRaw.length,
    annotations: {
      'org.opencontainers.image.ref.name': refName,
      'app.b8g.source.path': relPath,
      ...(manifestJson.artifactType ? { 'app.b8g.artifactType': manifestJson.artifactType } : {}),
    },
  };

  const existingIdx = index.manifests.findIndex(
    (m) => m.annotations?.['org.opencontainers.image.ref.name'] === refName,
  );
  if (existingIdx >= 0) index.manifests[existingIdx] = desc;
  else index.manifests.push(desc);
  stats.units++;
}

function verifyCentralCas(): void {
  const idxPath = join(CENTRAL_CAS, 'index.json');
  if (!existsSync(idxPath)) {
    throw new Error(`No central index.json at ${idxPath}`);
  }
  const index = JSON.parse(readFileSync(idxPath, 'utf8') as string) as OciIndex;
  let checkedManifests = 0;
  let checkedBlobs = 0;

  for (const m of index.manifests) {
    const [alg, hex] = m.digest.split(':') as ['sha512' | 'sha256', string];
    const p = join(CENTRAL_CAS, 'blobs', alg, hex);
    if (!existsSync(p)) throw new Error(`Missing manifest blob ${m.digest}`);
    const data = readFileSync(p) as Uint8Array;
    if (hashHex(alg, data) !== hex) throw new Error(`Corrupt manifest blob ${m.digest}`);
    checkedManifests++;
  }

  for (const alg of ['sha512', 'sha256'] as const) {
    const dir = join(CENTRAL_CAS, 'blobs', alg);
    if (!existsSync(dir)) continue;
    for (const hex of readdirSync(dir) as string[]) {
      const data = readFileSync(join(dir, hex)) as Uint8Array;
      if (hashHex(alg, data) !== hex) throw new Error(`Corrupt ${alg} blob ${hex}`);
      checkedBlobs++;
    }
  }
  console.log(
    `[oci-cas-add] VERIFIED central CAS: ${checkedManifests} linked units, ${checkedBlobs} SHA-verified blobs`,
  );
}

if (DO_VERIFY) {
  verifyCentralCas();
} else {
  const targets: string[] = [];
  if (ADD_DIR) targets.push(resolve(ADD_DIR));
  if (DO_SCAN || (!ADD_DIR && !DO_VERIFY)) findOciUnits(REPO_ROOT, targets);

  const index = loadOrInitIndex();
  const stats = { units: 0, blobsAdded: 0, blobsDeduped: 0, bytesSaved: 0 };
  const skipped: string[] = [];

  for (const t of targets) {
    try {
      ingestUnit(t, index, stats);
    } catch (err) {
      if (!SKIP_CORRUPT) throw err;
      const rel = resolve(t).slice(REPO_ROOT.length + 1).replace(/\\/g, '/');
      skipped.push(`${rel} (${(err as Error).message.split(':')[0]})`);
    }
  }
  index.manifests.sort((a, b) =>
    (a.annotations?.['org.opencontainers.image.ref.name'] ?? '').localeCompare(
      b.annotations?.['org.opencontainers.image.ref.name'] ?? '',
    ),
  );

  if (!DRY_RUN) {
    mkdirSync(CENTRAL_CAS, { recursive: true });
    writeFileSync(join(CENTRAL_CAS, 'oci-layout'), JSON.stringify({ imageLayoutVersion: '1.0.0' }, null, 2) + '\n');
    writeFileSync(join(CENTRAL_CAS, 'index.json'), JSON.stringify(index, null, 2) + '\n');
  }

  console.log(
    `[oci-cas-add] ${DRY_RUN ? 'DRY-RUN' : 'MIGRATED'} ${stats.units} OCI units -> ${CENTRAL_CAS}`,
  );
  console.log(
    `  blobs added=${stats.blobsAdded}, deduped=${stats.blobsDeduped} (${(stats.bytesSaved / 1024).toFixed(1)} KB saved), total outer index entries=${index.manifests.length}`,
  );
  if (skipped.length > 0) {
    console.log(`  skipped ${skipped.length} drifted/corrupt unit(s) (rebuild to re-ingest):`);
    for (const s of skipped) console.log(`    - ${s}`);
  }
}
