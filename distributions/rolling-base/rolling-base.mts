/* SPDX-License-Identifier: BSD-3-Clause */
/**
 * distributions/rolling-base/rolling-base.mts
 *
 * Universal `awesome-os-rolling-base` Pin & Distro Projector:
 *   - Arch without Arch  (`--project=arch`)   -> /var/lib/pacman/local/<pkg>-<ver>/desc
 *   - Nix without Nix    (`--project=nix`)    -> /nix/store CAS pin map + flake.lock
 *   - Debian w/o Debian  (`--project=debian`) -> /var/lib/dpkg/status virtual Provides
 *
 * Usage:
 *   node distributions/rolling-base/rolling-base.mts [--summary]
 *   node distributions/rolling-base/rolling-base.mts --project=all --out=compiler/out/rolling-base
 */
import {
  dirOf,
  join,
  mkdirSync,
  readFileSync,
  resolve,
  sha512Hex,
  writeFileSync,
} from '../../interface/stealify-lang/host-node.mts';

interface RollingComponent {
  readonly id: string;
  readonly ociRef: string;
  readonly artifact: string;
  readonly sizeMB: number;
  readonly replaces: {
    readonly arch: readonly string[];
    readonly nix: readonly string[];
    readonly debian: readonly string[];
  };
  readonly legacySizeMB: number;
}

interface RollingBaseManifest {
  readonly schemaVersion: number;
  readonly distribution: string;
  readonly channel: string;
  readonly version: string;
  readonly casRoot: string;
  readonly license: string;
  readonly components: readonly RollingComponent[];
}

const HERE = dirOf(import.meta.url);
const MANIFEST_PATH = join(HERE, 'rolling-base.manifest.json');
const manifest = JSON.parse(readFileSync(MANIFEST_PATH, 'utf8') as string) as RollingBaseManifest;

function projectArch(outDir: string): number {
  const localDir = join(outDir, 'arch', 'var', 'lib', 'pacman', 'local');
  mkdirSync(localDir, { recursive: true });
  let count = 0;
  for (const c of manifest.components) {
    for (const pkg of c.replaces.arch) {
      const pkgDir = join(localDir, `${pkg}-${manifest.version}-1`);
      mkdirSync(pkgDir, { recursive: true });
      const desc = [
        '%NAME%', pkg, '',
        '%VERSION%', `${manifest.version}-1`, '',
        '%DESC%', `Provided by AwesomeOs Rolling Base (${c.id} -> ${c.ociRef})`, '',
        '%ARCH%', 'x86_64', '',
        '%SIZE%', String(Math.round(c.sizeMB * 1048576)), '',
        '%VALIDATION%', 'sha512', '',
        '%PROVIDES%', pkg, `awesome-os-${c.id}`, '',
      ].join('\n');
      writeFileSync(join(pkgDir, 'desc'), desc, 'utf8');
      count++;
    }
  }
  return count;
}

function projectNix(outDir: string): number {
  const nixDir = join(outDir, 'nix');
  mkdirSync(nixDir, { recursive: true });
  const storePaths: Record<string, { storePath: string; ociRef: string; component: string }> = {};
  let count = 0;
  for (const c of manifest.components) {
    const hash32 = sha512Hex(`${manifest.version}:${c.id}:${c.ociRef}`).slice(0, 32);
    for (const attr of c.replaces.nix) {
      storePaths[attr] = {
        storePath: `/nix/store/${hash32}-${c.id}-${manifest.version}`,
        ociRef: c.ociRef,
        component: c.id,
      };
      count++;
    }
  }
  writeFileSync(
    join(nixDir, 'nix-store-projection.json'),
    JSON.stringify({
      distribution: manifest.distribution,
      version: manifest.version,
      casRoot: manifest.casRoot,
      mode: 'nix-without-nix',
      storePaths,
    }, null, 2),
    'utf8',
  );
  return count;
}

function projectDebian(outDir: string): number {
  const dpkgDir = join(outDir, 'debian', 'var', 'lib', 'dpkg');
  mkdirSync(dpkgDir, { recursive: true });
  const stanzas: string[] = [];
  let count = 0;
  for (const c of manifest.components) {
    for (const pkg of c.replaces.debian) {
      stanzas.push([
        `Package: ${pkg}`,
        'Status: install ok installed',
        'Priority: optional',
        'Section: awesome-os-rolling-base',
        `Installed-Size: ${Math.max(1, Math.round(c.sizeMB * 1024))}`,
        'Maintainer: AwesomeOs Rolling Base <rolling@awesome-os.dev>',
        'Architecture: amd64',
        `Version: ${manifest.version}-b8g1`,
        `Provides: ${pkg}, awesome-os-${c.id}`,
        `Description: Provided by AwesomeOs Rolling Base (${c.id} -> ${c.ociRef})`,
        '',
      ].join('\n'));
      count++;
    }
  }
  writeFileSync(join(dpkgDir, 'status'), stanzas.join('\n'), 'utf8');
  return count;
}

const args = process.argv.slice(2);
let projectTarget = '';
let outDir = resolve(HERE, '..', '..', 'compiler', 'out', 'rolling-base');

for (const a of args) {
  if (a.startsWith('--project=')) projectTarget = a.slice(10);
  else if (a.startsWith('--out=')) outDir = resolve(a.slice(6));
}

const totalB8gMB = manifest.components.reduce((s, c) => s + c.sizeMB, 0);
const totalLegacyMB = manifest.components.reduce((s, c) => s + c.legacySizeMB, 0);
const savedPct = ((1 - totalB8gMB / totalLegacyMB) * 100).toFixed(2);

console.log(`[rolling-base] ${manifest.distribution} (${manifest.channel} ${manifest.version})`);
console.log(`  components : ${manifest.components.length} unified B8G rolling pins`);
console.log(`  footprint  : ${totalB8gMB.toFixed(2)} MB vs ${totalLegacyMB.toFixed(0)} MB legacy (${savedPct}% bloat eliminated)`);
for (const c of manifest.components) {
  console.log(
    `  - ${c.id.padEnd(20)} ${c.sizeMB.toFixed(2).padStart(6)} MB  (replaces ${c.legacySizeMB.toString().padStart(4)} MB: ` +
    `arch=${c.replaces.arch.length}, nix=${c.replaces.nix.length}, deb=${c.replaces.debian.length})`,
  );
}

if (projectTarget) {
  if (projectTarget === 'arch' || projectTarget === 'all') {
    const n = projectArch(outDir);
    console.log(`[rolling-base] PROJECT arch   -> ${join(outDir, 'arch', 'var', 'lib', 'pacman', 'local')} (${n} pacman pins)`);
  }
  if (projectTarget === 'nix' || projectTarget === 'all') {
    const n = projectNix(outDir);
    console.log(`[rolling-base] PROJECT nix    -> ${join(outDir, 'nix', 'nix-store-projection.json')} (${n} /nix/store CAS pins)`);
  }
  if (projectTarget === 'debian' || projectTarget === 'all') {
    const n = projectDebian(outDir);
    console.log(`[rolling-base] PROJECT debian -> ${join(outDir, 'debian', 'var', 'lib', 'dpkg', 'status')} (${n} dpkg stanzas)`);
  }
}
