/* SPDX-License-Identifier: BSD-3-Clause */
/**
 * compiler/oci/oci-core.mts
 *
 * Shared central `.awesome-oci/` OCI 1.1 Image Layout reader for `oci-ls`,
 * `oci-find`, and `oci-grep` (zero raw `node:*` imports).
 */
import {
  dirOf,
  existsSync,
  join,
  readFileSync,
  resolve,
} from '../../interface/stealify-lang/host-node.mts';

export interface OciDescriptor {
  readonly mediaType: string;
  readonly digest: string;
  readonly size: number;
  readonly annotations?: Record<string, string>;
}

export interface OciIndex {
  readonly schemaVersion: 2;
  readonly mediaType: string;
  readonly manifests: OciDescriptor[];
}

export function resolveCentralCas(argv: string[]): string {
  const i = argv.indexOf('--cas');
  if (i >= 0 && i + 1 < argv.length) return resolve(argv[i + 1]);
  return join(resolve(dirOf(import.meta.url), '..', '..'), '.awesome-oci');
}

export function loadCentralIndex(casDir: string): OciIndex {
  const p = join(casDir, 'index.json');
  if (!existsSync(p)) throw new Error(`Central OCI index not found: ${p}`);
  return JSON.parse(readFileSync(p, 'utf8') as string) as OciIndex;
}

export function readCasBlob(casDir: string, digest: string): Uint8Array | null {
  const [alg, hex] = digest.split(':');
  if (!alg || !hex) return null;
  const p = join(casDir, 'blobs', alg, hex);
  return existsSync(p) ? (readFileSync(p) as Uint8Array) : null;
}

export function refOf(d: OciDescriptor): string {
  return d.annotations?.['org.opencontainers.image.ref.name'] ?? d.digest.slice(0, 23);
}
