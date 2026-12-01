/* SPDX-License-Identifier: BSD-3-Clause */
/* Usage: node compiler/oci/oci-grep.mts <pattern> [--cas <dir>] */
import { loadCentralIndex, readCasBlob, refOf, resolveCentralCas } from './oci-core.mts';

const pat = process.argv[2];
if (!pat || pat.startsWith('--')) { console.error('usage: oci-grep <pattern> [--cas <dir>]'); process.exit(1); }

const cas = resolveCentralCas(process.argv);
const idx = loadCentralIndex(cas);
const dec = new TextDecoder('utf-8');
let hits = 0;

for (const m of idx.manifests) {
  const raw = readCasBlob(cas, m.digest);
  if (!raw) continue;
  const ref = refOf(m);
  const lines = dec.decode(raw).split(/\r?\n/);
  for (let i = 0; i < lines.length; i++) {
    if (lines[i].includes(pat)) {
      console.log(`${ref}@manifest:${i + 1}: ${lines[i].trim()}`);
      hits++;
    }
  }
}
if (hits === 0) process.exit(1);
