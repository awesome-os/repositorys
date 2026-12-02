/* SPDX-License-Identifier: BSD-3-Clause */
/**
 * distributions/rolling-base/legacy-registry-projectors.mts
 *
 * Epic #89 / #95 — Native Legacy Package-Manager Index Projectors (10 Ecosystems).
 *
 * Indexes & versions both the AwesomeOs core stack (`awesome-os/lo`, `sectium-fb`,
 * `rolling-base`, `b8g-kernel`, `b8g-cc`) and the Top-10 foundational packages of
 * every legacy registry using strictly valid SemVer 2.0.0 BlastTriplets:
 *
 *   `0.0.0-<inc>+<abi12>.<ast12>.<src12>`
 *
 * so any booted AwesomeOs machine can directly link into all 10 ecosystems via
 * `awesome-os/awesome-oci` (`E:\awesome-os.oci` / `cas-00..ff`) with zero legacy
 * package manager binaries installed.
 *
 * Usage:
 *   node distributions/rolling-base/legacy-registry-projectors.mts --selftest
 *   node distributions/rolling-base/legacy-registry-projectors.mts --emit-dir=compiler/out/registry-indexes
 */
import {
  mkdirSync,
  resolve,
  writeFileSync,
} from '../../interface/stealify-lang/host-node.mts';
import { toSemverTriplet } from '../../interface/stealify-lang/blast-triplet.mts';
import { AWESOME_OS_LOCK } from './rolling-base.lock.mts';
import { buildRegistryTop10Catalog, type RegistryTop10Pin } from './registry-top10.mts';

export interface ProjectedRegistryIndex {
  readonly ecosystem: string;
  readonly filename: string;
  readonly content: string;
  readonly entries: number;
}

export function projectAllLegacyRegistries(): readonly ProjectedRegistryIndex[] {
  const pins = buildRegistryTop10Catalog();
  const byEco = new Map<string, RegistryTop10Pin[]>();
  for (const p of pins) {
    const arr = byEco.get(p.ecosystem) ?? [];
    arr.push(p);
    byEco.set(p.ecosystem, arr);
  }

  const stackSemver = toSemverTriplet(AWESOME_OS_LOCK.rollingBaseTriplet, 1);
  const out: ProjectedRegistryIndex[] = [];

  /* 1. npm -> package.json */
  const npmPins = byEco.get('npm') ?? [];
  out.push({
    ecosystem: 'npm',
    filename: 'npm/package.json',
    entries: npmPins.length + 1,
    content: `${JSON.stringify({
      name: '@awesome-os/rolling-base-index',
      version: stackSemver,
      private: true,
      dependencies: Object.fromEntries(npmPins.map((p) => [p.name, p.semver])),
      awesomeOsOci: Object.fromEntries(npmPins.map((p) => [p.name, { ociRef: p.ociRef, shardTag: p.shardTag }])),
    }, null, 2)}\n`,
  });

  /* 2. cargo -> Cargo.toml */
  const cargoPins = byEco.get('cargo') ?? [];
  out.push({
    ecosystem: 'cargo',
    filename: 'cargo/Cargo.toml',
    entries: cargoPins.length + 1,
    content: [
      '[package]',
      'name = "awesome-os-rolling-base-index"',
      `version = "${stackSemver}"`,
      'edition = "2024"',
      '',
      '[dependencies]',
      ...cargoPins.map((p) => `${p.name} = "=${p.semver}" # ${p.ociRef}`),
      '',
    ].join('\n'),
  });

  /* 3. pypi -> pyproject.toml */
  const pypiPins = byEco.get('pypi') ?? [];
  out.push({
    ecosystem: 'pypi',
    filename: 'pypi/pyproject.toml',
    entries: pypiPins.length + 1,
    content: [
      '[project]',
      'name = "awesome-os-rolling-base-index"',
      `version = "0.0.0.dev1+${AWESOME_OS_LOCK.rollingBaseTriplet}"`,
      'dependencies = [',
      ...pypiPins.map((p) => `  "${p.name}==0.0.0.dev1+${p.triplet}", # ${p.semver} -> ${p.ociRef}`),
      ']',
      '',
    ].join('\n'),
  });

  /* 4. go -> go.mod */
  const goPins = byEco.get('go') ?? [];
  out.push({
    ecosystem: 'go',
    filename: 'go/go.mod',
    entries: goPins.length + 1,
    content: [
      `module awesome-os.github.io/rolling-base // ${stackSemver}`,
      'go 1.24',
      '',
      'require (',
      ...goPins.map((p) => `\t${p.name} v${p.semver} // ${p.ociRef}`),
      ')',
      '',
    ].join('\n'),
  });

  /* 5. apt / dpkg -> dpkg-status */
  const aptPins = byEco.get('apt') ?? [];
  out.push({
    ecosystem: 'apt',
    filename: 'apt/dpkg-status',
    entries: aptPins.length + 1,
    content: [
      `Package: awesome-os-rolling-base\nStatus: install ok installed\nVersion: ${stackSemver}\nArchitecture: amd64\n`,
      ...aptPins.map(
        (p) => `Package: ${p.name}\nStatus: install ok installed\nVersion: ${p.semver}\nX-Awesome-OCI: ${p.ociRef}\n`,
      ),
    ].join('\n'),
  });

  /* 6. pacman -> pacman-desc */
  const pacPins = byEco.get('pacman') ?? [];
  out.push({
    ecosystem: 'pacman',
    filename: 'pacman/pacman.index',
    entries: pacPins.length + 1,
    content: [
      `%NAME%\nawesome-os-rolling-base\n%VERSION%\n${stackSemver}\n`,
      ...pacPins.map(
        (p) => `%NAME%\n${p.name}\n%VERSION%\n${p.semver}\n%AWESOME_OCI%\n${p.ociRef}\n`,
      ),
    ].join('\n'),
  });

  /* 7. vcpkg -> vcpkg.json */
  const vcpkgPins = byEco.get('vcpkg') ?? [];
  out.push({
    ecosystem: 'vcpkg',
    filename: 'vcpkg/vcpkg.json',
    entries: vcpkgPins.length + 1,
    content: `${JSON.stringify({
      name: 'awesome-os-rolling-base-index',
      'version-semver': stackSemver,
      dependencies: vcpkgPins.map((p) => p.name),
      overrides: vcpkgPins.map((p) => ({ name: p.name, version: p.semver })),
    }, null, 2)}\n`,
  });

  /* 8. winget -> winget-index.yaml */
  const wingetPins = byEco.get('winget') ?? [];
  out.push({
    ecosystem: 'winget',
    filename: 'winget/winget-index.yaml',
    entries: wingetPins.length + 1,
    content: [
      `# AwesomeOs WinGet BlastTriplet Index (${stackSemver})`,
      'ManifestType: awesome-os-oci-index',
      'Packages:',
      ...wingetPins.map((p) => `  - PackageIdentifier: ${p.name}\n    PackageVersion: ${p.semver}\n    OciRef: ${p.ociRef}`),
      '',
    ].join('\n'),
  });

  /* 9. composer -> composer.json */
  const compPins = byEco.get('composer') ?? [];
  out.push({
    ecosystem: 'composer',
    filename: 'composer/composer.json',
    entries: compPins.length + 1,
    content: `${JSON.stringify({
      name: 'awesome-os/rolling-base-index',
      version: stackSemver,
      require: Object.fromEntries(compPins.map((p) => [p.name, p.semver])),
      extra: { 'awesome-oci': Object.fromEntries(compPins.map((p) => [p.name, p.ociRef])) },
    }, null, 2)}\n`,
  });

  /* 10. gem -> Gemfile.awesome-oci */
  const gemPins = byEco.get('gem') ?? [];
  out.push({
    ecosystem: 'gem',
    filename: 'gem/Gemfile.awesome-oci',
    entries: gemPins.length + 1,
    content: [
      `# AwesomeOs RubyGems BlastTriplet Index (${stackSemver})`,
      'source "https://ghcr.io/awesome-os/awesome-oci"',
      ...gemPins.map((p) => `gem "${p.name}", "${p.semver}" # ${p.ociRef}`),
      '',
    ].join('\n'),
  });

  return Object.freeze(out);
}

const IS_MAIN =
  typeof process !== 'undefined' &&
  Array.isArray(process.argv) &&
  (process.argv[1] ?? '').replace(/\\/g, '/').endsWith('/legacy-registry-projectors.mts');

if (IS_MAIN) {
  const projected = projectAllLegacyRegistries();
  const emitArg = process.argv.find((a) => a.startsWith('--emit-dir='));
  if (emitArg) {
    const baseDir = resolve(emitArg.slice('--emit-dir='.length));
    for (const idx of projected) {
      const full = resolve(baseDir, idx.filename);
      mkdirSync(resolve(full, '..'), { recursive: true });
      writeFileSync(full, idx.content);
    }
    console.log(`[legacy-registry-projectors.mts] EMITTED ${projected.length}/10 native registry indexes -> ${baseDir}`);
  } else if (process.argv.includes('--selftest')) {
    if (projected.length !== 10) throw new Error(`Expected 10 registry indexes, got ${projected.length}`);
    let totalEntries = 0;
    for (const idx of projected) {
      if (!idx.content.includes('0.0.0-1+') && !idx.content.includes('0.0.0.dev1+')) {
        throw new Error(`Missing SemVer triplet in ${idx.ecosystem}`);
      }
      totalEntries += idx.entries;
    }
    console.log(
      `[legacy-registry-projectors.mts] PASS: ${projected.length}/10 native legacy registry projectors verified ` +
      `(${totalEntries} indexed stack + Top-10 entries -> awesome-os/awesome-oci)`,
    );
  }
}
