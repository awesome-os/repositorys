/* SPDX-License-Identifier: BSD-3-Clause */
/**
 * sandbox-pnpm — Lockfile-driven polyglot package projector for native-ai-sandbox.
 *
 * Parses pnpm-lock.yaml (and other lockfile formats) with zero node_modules
 * dependencies and mounts a deterministic package manifest into the sandbox's
 * copy-on-write filesystem.
 */
import type { Sandbox } from './index.mts';

export interface LockPackageEntry {
  readonly name: string;
  readonly version: string;
  readonly ecosystem: 'npm' | 'pypi' | 'cargo' | 'unknown';
  readonly integrity?: string;
}

export interface ParsedLockfile {
  readonly lockfileVersion: string;
  readonly packages: readonly LockPackageEntry[];
}

/**
 * Parse a pnpm-lock.yaml document into normalized package entries.
 * Zero external YAML parser dependencies — works in Browser and Node.
 */
export function parsePnpmLock(yaml: string): ParsedLockfile {
  const lines = yaml.split(/\r?\n/);
  let lockfileVersion = '9.0';
  let inPackages = false;
  const packages: LockPackageEntry[] = [];
  let current: { name: string; version: string; ecosystem: LockPackageEntry['ecosystem']; integrity?: string } | null = null;

  for (const raw of lines) {
    const verMatch = /^lockfileVersion:\s*['"]?([^'"\s]+)['"]?/.exec(raw);
    if (verMatch) {
      lockfileVersion = verMatch[1];
      continue;
    }
    if (/^packages:\s*$/.test(raw)) {
      inPackages = true;
      continue;
    }
    if (inPackages && /^[A-Za-z0-9_-]+:/.test(raw)) {
      inPackages = false;
      continue;
    }
    if (!inPackages) continue;

    /* Package header at 2-space indent: `  pkg@1.2.3:`, `  '@scope/pkg@1.2.3':`, `  'pypi:numpy@2.2.0':` */
    const pkgMatch = /^  (['"]?)\/?(\S+?)\1:\s*$/.exec(raw);
    if (pkgMatch) {
      const spec = pkgMatch[2];
      const atIdx = spec.lastIndexOf('@');
      if (atIdx > 0) {
        const name = spec.slice(0, atIdx);
        const version = spec.slice(atIdx + 1).replace(/\(.*$/, '');
        const ecosystem: LockPackageEntry['ecosystem'] =
          name.startsWith('pypi:') ? 'pypi' : name.startsWith('cargo:') ? 'cargo' : 'npm';
        current = { name, version, ecosystem };
        packages.push(current);
      }
      continue;
    }

    if (current) {
      const intMatch = /integrity:\s*([^\s,}]+)/.exec(raw);
      if (intMatch) current.integrity = intMatch[1];
    }
  }

  return { lockfileVersion, packages };
}

/**
 * Project a parsed lockfile into `/sandbox.lock.json` inside the sandbox's CoW FS.
 */
export function mountLockfile(sandbox: Sandbox, yaml: string): ParsedLockfile {
  const parsed = parsePnpmLock(yaml);
  sandbox.fs.writeFile('/sandbox.lock.json', JSON.stringify(parsed, null, 2) + '\n');
  return parsed;
}
