/* SPDX-License-Identifier: BSD-3-Clause */
/* Usage: node compiler/oci/oci-ls.mts [--cas <dir>] */
import { loadCentralIndex, refOf, resolveCentralCas } from './oci-core.mts';

const cas = resolveCentralCas(process.argv);
const idx = loadCentralIndex(cas);
console.log('TYPE                              SIZE    DIGEST          REF');
for (const m of idx.manifests) {
  const typ = (m.annotations?.['app.b8g.artifactType'] ?? m.mediaType).padEnd(33);
  const sz = String(m.size).padEnd(7);
  const dig = m.digest.slice(0, 14).padEnd(15);
  console.log(`${typ} ${sz} ${dig} ${refOf(m)}`);
}
