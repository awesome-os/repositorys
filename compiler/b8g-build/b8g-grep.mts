/* SPDX-License-Identifier: BSD-3-Clause */
/* Usage: node compiler/b8g-build/b8g-grep.mts <file.b8g> <pattern> */
import { loadB8gVolume } from './b8g-core.mts';

const file = process.argv[2];
const pat = process.argv[3];
if (!file || !pat) { console.error('usage: b8g-grep <file.b8g> <pattern>'); process.exit(1); }

const dec = new TextDecoder('utf-8');
let hits = 0;
for (const e of loadB8gVolume(file, true)) {
  if (e.kind !== 'txt') continue;
  const lines = dec.decode(e.bytes).split(/\r?\n/);
  for (let i = 0; i < lines.length; i++) {
    if (lines[i].includes(pat)) {
      console.log(`${e.path}:${i + 1}: ${lines[i]}`);
      hits++;
    }
  }
}
if (hits === 0) process.exit(1);
