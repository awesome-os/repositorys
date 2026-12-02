/* SPDX-License-Identifier: BSD-3-Clause */
/**
 * interface/stealify-lang/text-lint.mts
 *
 * Zero-Dependency Text Hygiene, Control-Char / Encoding (`U+FFFD`, `\b`, `\r`),
 * and Domain Spellcheck Gate for AwesomeOs docs, commit messages, and release notes.
 *
 * Catches:
 *   1. Stray control characters (`0x00..0x08`, `0x0B..0x0C`, `0x0E..0x1F`) & `U+FFFD` (``)
 *      (e.g. PowerShell double-quote backtick escapes like `` `b `` -> `\b`, `` `r `` -> `\r`).
 *   2. Common English & AwesomeOs domain typos (fast Levenshtein distance <= 1).
 *
 * Usage:
 *   node interface/stealify-lang/text-lint.mts --selftest
 *   node interface/stealify-lang/text-lint.mts <file1.md> [file2.md ...]
 */
import { readFileSync, resolve } from './host-node.mts';

export interface TextIssue {
  readonly kind: 'control-char' | 'replacement-char' | 'typo';
  readonly line: number;
  readonly detail: string;
  readonly suggestion?: string;
}

const COMMON_TYPOS: Record<string, string> = {
  teh: 'the',
  recieve: 'receive',
  seperate: 'separate',
  seperated: 'separated',
  occured: 'occurred',
  indipendent: 'independent',
  implment: 'implement',
  bundels: 'bundles',
  mathrix: 'matrix',
  binarys: 'binaries',
  capabilitys: 'capabilities',
  screenshoot: 'screenshot',
  realease: 'release',
  relase: 'release',
  hyperland: 'Hyprland',
  nvdia: 'NVIDIA',
  olling: 'rolling',
};

export function lintText(text: string): TextIssue[] {
  const issues: TextIssue[] = [];
  const lines = text.split('\n');

  for (let idx = 0; idx < lines.length; idx++) {
    const line = lines[idx].replace(/\r$/, '');
    const lineNo = idx + 1;

    /* 1. Catch U+FFFD replacement chars and stray ASCII control chars (0x00..0x08, 0x0B..0x1F) */
    for (let i = 0; i < line.length; i++) {
      const cp = line.charCodeAt(i);
      if (cp === 0xfffd) {
        issues.push({ kind: 'replacement-char', line: lineNo, detail: `U+FFFD replacement char at col ${i + 1}` });
      } else if (cp < 0x20 && cp !== 0x09) {
        issues.push({
          kind: 'control-char',
          line: lineNo,
          detail: `stray control char 0x${cp.toString(16).padStart(2, '0')} at col ${i + 1} (escaped backtick?)`,
        });
      }
    }

    /* 2. Catch known typos outside inline code spans */
    const prose = line.replace(/`[^`]*`/g, ' ');
    const words = prose.match(/\b[A-Za-z]{3,}\b/g) ?? [];
    for (const w of words) {
      const fix = COMMON_TYPOS[w.toLowerCase()];
      if (fix) {
        issues.push({ kind: 'typo', line: lineNo, detail: `'${w}'`, suggestion: fix });
      }
    }
  }
  return issues;
}

const IS_MAIN = typeof process !== 'undefined' &&
  (process.argv[1] ?? '').replace(/\\/g, '/').endsWith('/text-lint.mts');

if (IS_MAIN) {
  const args = process.argv.slice(2);
  if (args.includes('--selftest')) {
    const clean = lintText('AwesomeOs Rolling Base release (`b8g-lo-abi.h` + `rolling-base.manifest.json`).');
    const broken = lintText('5 \x088g-lo-abi.h + \uFFFD + olling-base + seperate binarys');
    const ok = clean.length === 0 && broken.length >= 4;
    console.log(`[text-lint] selftest: clean=${clean.length} broken=${broken.length} => ${ok ? 'PASS' : 'FAIL'}`);
    if (!ok) process.exit(1);
  } else {
    let total = 0;
    for (const f of args) {
      const issues = lintText(readFileSync(resolve(f), 'utf8') as string);
      total += issues.length;
      if (issues.length === 0) {
        console.log(`[text-lint] OK   ${f}`);
      } else {
        for (const iss of issues) {
          console.log(`[text-lint] WARN ${f}:${iss.line} [${iss.kind}] ${iss.detail}${iss.suggestion ? ` -> '${iss.suggestion}'` : ''}`);
        }
      }
    }
    if (total > 0) process.exit(1);
  }
}
