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
 *   node compiler/oci/oci-cas-add.mts --scan [--dry-run] [--skip-corrupt]
 *   node compiler/oci/oci-cas-add.mts --add <unit-dir> [--cas <central-dir>]
 *   node compiler/oci/oci-cas-add.mts --ingest-dir <dir> --ref <name> [--index-only] [--artifact-type <t>]
 *   node compiler/oci/oci-cas-add.mts --verify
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
const INDEX_ONLY = process.argv.includes('--index-only');
const ADD_DIR = argVal('--add');
const INGEST_DIR = argVal('--ingest-dir');
const REF_NAME = argVal('--ref');
const RENAME_FROM = argVal('--rename-from');
const RENAME_TO = argVal('--rename-to');
const ARTIFACT_TYPE = argVal('--artifact-type') ?? 'application/vnd.b8g.volume.v1';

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

function classifyBytes(data: Uint8Array): 'exe' | 'vol' | 'txt' | 'bin' {
  if (data.length >= 4) {
    if (data[0] === 0x33 && data[1] === 0x47 && data[2] === 0x38 && data[3] === 0x42) return 'vol';
    if (data[0] === 0x4d && data[1] === 0x5a) return 'exe'; /* PE MZ */
    if (data[0] === 0x7f && data[1] === 0x45 && data[2] === 0x4c && data[3] === 0x46) return 'exe'; /* ELF */
    if (data[0] === 0x00 && data[1] === 0x61 && data[2] === 0x73 && data[3] === 0x6d) return 'exe'; /* WASM */
  }
  const sample = Math.min(data.length, 512);
  let nonText = 0;
  for (let i = 0; i < sample; i++) {
    const b = data[i];
    if (b === 0) return 'bin';
    if (b < 9 || (b > 13 && b < 32)) nonText++;
  }
  return sample > 0 && nonText === 0 ? 'txt' : 'bin';
}

function walkFiles(dir: string, out: string[]): void {
  const entries = readdirSync(dir, { withFileTypes: true }) as unknown as {
    name: string;
    isDirectory(): boolean;
    isFile(): boolean;
  }[];
  for (const e of entries) {
    const full = join(dir, e.name);
    if (e.isDirectory()) walkFiles(full, out);
    else if (e.isFile()) out.push(full);
  }
}

function ingestDirectory(
  srcDir: string,
  refName: string,
  index: OciIndex,
  stats: { units: number; blobsAdded: number; blobsDeduped: number; bytesSaved: number },
): void {
  const root = resolve(srcDir);
  if (!existsSync(root)) throw new Error(`Directory not found: ${root}`);
  const files: string[] = [];
  walkFiles(root, files);
  files.sort();

  const dstSha512 = join(CENTRAL_CAS, 'blobs', 'sha512');
  if (!DRY_RUN) mkdirSync(dstSha512, { recursive: true });

  const layers: OciDescriptor[] = [];
  let totalBytes = 0;

  for (const f of files) {
    const data = readFileSync(f) as Uint8Array;
    const digest = hashHex('sha512', data);
    const rel = f.slice(root.length + 1).replace(/\\/g, '/');
    const kind = classifyBytes(data);
    totalBytes += data.length;

    if (!INDEX_ONLY) {
      const dst = join(dstSha512, digest);
      if (existsSync(dst)) {
        stats.blobsDeduped++;
        stats.bytesSaved += data.length;
      } else {
        if (!DRY_RUN) writeFileSync(dst, data);
        stats.blobsAdded++;
      }
    }

    layers.push({
      mediaType: 'application/vnd.b8g.cas-blob.v1',
      digest: `sha512:${digest}`,
      size: data.length,
      annotations: {
        'org.opencontainers.image.title': rel,
        'app.b8g.kind': kind,
        'app.b8g.external.path': f.replace(/\\/g, '/'),
      },
    });
  }

  const emptyConfig = Buffer.from('{}', 'utf8');
  const emptyDigest = sha512Hex(emptyConfig);
  if (!DRY_RUN && !existsSync(join(dstSha512, emptyDigest))) {
    writeFileSync(join(dstSha512, emptyDigest), emptyConfig);
  }

  const manifestObj = {
    schemaVersion: 2,
    mediaType: 'application/vnd.oci.image.manifest.v1+json',
    artifactType: ARTIFACT_TYPE,
    config: {
      mediaType: 'application/vnd.oci.empty.v1+json',
      digest: `sha512:${emptyDigest}`,
      size: emptyConfig.length,
    },
    layers,
    annotations: {
      'org.opencontainers.image.ref.name': refName,
      'app.b8g.source.path': root.replace(/\\/g, '/'),
      'app.b8g.cas.materialized': INDEX_ONLY ? 'index-only' : 'blobs',
      'app.b8g.file.count': String(layers.length),
      'app.b8g.total.bytes': String(totalBytes),
    },
  };

  const manifestRaw = Buffer.from(JSON.stringify(manifestObj, null, 2) + '\n', 'utf8');
  const manifestDigest = sha512Hex(manifestRaw);
  if (!DRY_RUN) writeFileSync(join(dstSha512, manifestDigest), manifestRaw);

  const desc: OciDescriptor = {
    mediaType: 'application/vnd.oci.image.manifest.v1+json',
    digest: `sha512:${manifestDigest}`,
    size: manifestRaw.length,
    annotations: {
      'org.opencontainers.image.ref.name': refName,
      'app.b8g.source.path': root.replace(/\\/g, '/'),
      'app.b8g.artifactType': ARTIFACT_TYPE,
      'app.b8g.cas.materialized': INDEX_ONLY ? 'index-only' : 'blobs',
      'app.b8g.file.count': String(layers.length),
      'app.b8g.total.bytes': String(totalBytes),
    },
  };

  const existingIdx = index.manifests.findIndex(
    (m) => m.annotations?.['org.opencontainers.image.ref.name'] === refName,
  );
  if (existingIdx >= 0) index.manifests[existingIdx] = desc;
  else index.manifests.push(desc);
  stats.units++;
}

if (DO_VERIFY) {
  verifyCentralCas();
} else if (RENAME_FROM && RENAME_TO) {
  const index = loadOrInitIndex();
  const entry = index.manifests.find((m) => m.annotations?.['org.opencontainers.image.ref.name'] === RENAME_FROM);
  if (!entry) throw new Error(`Ref not found in central CAS: ${RENAME_FROM}`);
  entry.annotations = { ...(entry.annotations ?? {}), 'org.opencontainers.image.ref.name': RENAME_TO };
  index.manifests.sort((a, b) =>
    (a.annotations?.['org.opencontainers.image.ref.name'] ?? '').localeCompare(
      b.annotations?.['org.opencontainers.image.ref.name'] ?? '',
    ),
  );
  if (!DRY_RUN) {
    writeFileSync(join(CENTRAL_CAS, 'index.json'), JSON.stringify(index, null, 2) + '\n');
  }
  console.log(`[oci-cas-add] RENAMED ref ${RENAME_FROM} -> ${RENAME_TO} (O(1) index update)`);
} else if (INGEST_DIR) {
  if (!REF_NAME) throw new Error('--ingest-dir requires --ref <name>');
  const index = loadOrInitIndex();
  const stats = { units: 0, blobsAdded: 0, blobsDeduped: 0, bytesSaved: 0 };
  ingestDirectory(INGEST_DIR, REF_NAME, index, stats);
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
  const entry = index.manifests.find((m) => m.annotations?.['org.opencontainers.image.ref.name'] === REF_NAME);
  const fc = entry?.annotations?.['app.b8g.file.count'] ?? '0';
  const mb = (Number(entry?.annotations?.['app.b8g.total.bytes'] ?? '0') / (1024 * 1024)).toFixed(1);
  console.log(
    `[oci-cas-add] ${INDEX_ONLY ? 'INDEXED (--index-only)' : 'INGESTED'} ${REF_NAME} (${fc} files, ${mb} MB) -> ${CENTRAL_CAS}`,
  );
  if (!INDEX_ONLY) {
    console.log(`  blobs added=${stats.blobsAdded}, deduped=${stats.blobsDeduped} (${(stats.bytesSaved / 1024).toFixed(1)} KB saved)`);
  }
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
