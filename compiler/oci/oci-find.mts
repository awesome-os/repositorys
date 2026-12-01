/* SPDX-License-Identifier: BSD-3-Clause */
/* Usage: node compiler/oci/oci-find.mts <pattern> [--cas <dir>] */
import { loadCentralIndex, refOf, resolveCentralCas } from './oci-core.mts';

const pat = (process.argv[2] && !process.argv[2].startsWith('--') ? process.argv[2] : '').toLowerCase();
const cas = resolveCentralCas(process.argv);
const idx = loadCentralIndex(cas);

let hits = 0;
for (const m of idx.manifests) {
  const ref = refOf(m);
  const src = m.annotations?.['app.b8g.source.path'] ?? '';
  const typ = m.annotations?.['app.b8g.artifactType'] ?? '';
  const hay = `${ref} ${src} ${typ} ${m.digest}`.toLowerCase();
  if (pat && !hay.includes(pat)) continue;
  console.log(`${ref}  [${typ || 'manifest'}]  ${m.digest.slice(0, 23)}`);
  hits++;
}
if (hits === 0) process.exit(1);
