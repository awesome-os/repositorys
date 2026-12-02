/* SPDX-License-Identifier: BSD-3-Clause */
/**
 * compiler/oci/cas-release-sync.mts
 *
 * Sharded GitHub Releases CAS CDN (`cas-00`..`cas-ff`) + Typed `.lock.mts` Emitter.
 *
 * Maps `.awesome-oci/blobs/sha256/<hash>` deterministically in O(1) to:
 *   https://github.com/awesome-os/awesome-oci/releases/download/cas-<hash[0..2]>/<hash>
 *
 * Also emits human-readable, `git diff`-able, directly importable `.lock.mts`
 * release lockfiles so every release records exact blobs, sizes, and CDN URLs.
 *
 * Usage:
 *   node compiler/oci/cas-release-sync.mts --selftest
 *   node compiler/oci/cas-release-sync.mts --emit-lock=<out.lock.mts> --tag=<tag> <file1> [file2 ...]
 *   node compiler/oci/cas-release-sync.mts --pull=<sha256>
 */
import {
  createHash,
  createWriteStream,
  dirOf,
  existsSync,
  join,
  mkdirSync,
  pipeline,
  Readable,
  readFileSync,
  renameSync,
  resolve,
  statSync,
  writeFileSync,
} from '../../interface/stealify-lang/host-node.mts';

export const DEFAULT_CAS_REPO = 'awesome-os/awesome-oci';

export interface LockBlobEntry {
  readonly name: string;
  readonly sha256: string;
  readonly bytes: number;
  readonly shardTag: string;
  readonly url: string;
}

export function shardTagFor(sha256: string): string {
  return `cas-${sha256.slice(0, 2).toLowerCase()}`;
}

export function casReleaseUrl(sha256: string, repo = DEFAULT_CAS_REPO): string {
  const hex = sha256.replace(/^sha256:/, '').toLowerCase();
  return `https://github.com/${repo}/releases/download/${shardTagFor(hex)}/${hex}`;
}

const HERE = dirOf(import.meta.url);
const REPO_ROOT = resolve(HERE, '..', '..');
const BLOBS_DIR = join(REPO_ROOT, '.awesome-oci', 'blobs', 'sha256');

export async function pullCasBlob(sha256: string, repo = DEFAULT_CAS_REPO): Promise<string> {
  const hex = sha256.replace(/^sha256:/, '').toLowerCase();
  mkdirSync(BLOBS_DIR, { recursive: true });
  const dst = join(BLOBS_DIR, hex);
  if (existsSync(dst)) {
    console.log(`[cas-sync] CAS HIT  sha256:${hex.slice(0, 16)}...`);
    return dst;
  }
  const url = casReleaseUrl(hex, repo);
  console.log(`[cas-sync] PULL     ${url}`);
  const res = await fetch(url, { redirect: 'follow' });
  if (!res.ok || !res.body) throw new Error(`CAS pull failed (${res.status}): ${url}`);
  const tmp = `${dst}.part`;
  const hash = createHash('sha256');
  const ns = Readable.fromWeb(res.body as unknown as import('node:stream/web').ReadableStream);
  ns.on('data', (c: Buffer) => hash.update(c));
  await pipeline(ns, createWriteStream(tmp));
  const got = hash.digest('hex');
  if (got !== hex) throw new Error(`SHA-256 mismatch: got ${got}, want ${hex}`);
  renameSync(tmp, dst);
  console.log(`[cas-sync] VERIFIED sha256:${hex.slice(0, 16)}... -> ${dst}`);
  return dst;
}

export function emitLockMts(
  tag: string,
  filePaths: readonly string[],
  outPath: string,
  repo = DEFAULT_CAS_REPO,
): LockBlobEntry[] {
  const entries: LockBlobEntry[] = [];
  for (const fp of filePaths) {
    const abs = resolve(fp);
    const data = readFileSync(abs) as Uint8Array;
    const sha256 = createHash('sha256').update(data).digest('hex');
    const name = fp.replace(/\\/g, '/').split('/').pop() ?? fp;
    entries.push({
      name,
      sha256,
      bytes: statSync(abs).size,
      shardTag: shardTagFor(sha256),
      url: casReleaseUrl(sha256, repo),
    });
  }

  const lines = [
    '/* SPDX-License-Identifier: BSD-3-Clause */',
    `/** Auto-generated Release Lockfile for '${tag}' (sharded cas-00..ff CDN). */`,
    'export const RELEASE_LOCK = {',
    `  tag: ${JSON.stringify(tag)},`,
    `  registryRepo: ${JSON.stringify(repo)},`,
    `  generatedAt: ${JSON.stringify(new Date().toISOString())},`,
    '  artifacts: [',
    ...entries.map(
      (e) =>
        `    { name: ${JSON.stringify(e.name)}, sha256: ${JSON.stringify(e.sha256)}, bytes: ${e.bytes}, shardTag: ${JSON.stringify(e.shardTag)}, url: ${JSON.stringify(e.url)} },`,
    ),
    '  ],',
    '} as const;',
    '',
  ];
  mkdirSync(resolve(outPath, '..'), { recursive: true });
  writeFileSync(outPath, lines.join('\n'), 'utf8');
  return entries;
}

const IS_MAIN = typeof process !== 'undefined' &&
  (process.argv[1] ?? '').replace(/\\/g, '/').endsWith('/cas-release-sync.mts');

if (IS_MAIN) {
  const args = process.argv.slice(2);
  const emitArg = args.find((a) => a.startsWith('--emit-lock='));
  const { resolveRollingBaseManifest } = await import('../../distributions/rolling-base/rolling-base.manifest.mts');
  const tagArg = args.find((a) => a.startsWith('--tag='))?.slice(6) ?? resolveRollingBaseManifest().version;
  const pullArg = args.find((a) => a.startsWith('--pull='));
  const files = args.filter((a) => !a.startsWith('--'));

  if (args.includes('--selftest')) {
    const u = casReleaseUrl('ab1234567890');
    if (!u.endsWith('/releases/download/cas-ab/ab1234567890')) {
      throw new Error(`Unexpected shard URL: ${u}`);
    }
    console.log(`[cas-sync] PASS: 2-hex shard mapping verified -> ${u}`);
  } else if (pullArg) {
    await pullCasBlob(pullArg.slice(7));
  } else if (emitArg) {
    const out = resolve(emitArg.slice(12));
    const entries = emitLockMts(tagArg, files, out);
    console.log(`[cas-sync] EMITTED ${out} (${entries.length} pinned artifacts, tag=${tagArg})`);
  }
}
