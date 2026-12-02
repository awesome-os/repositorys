/* SPDX-License-Identifier: BSD-3-Clause */
/**
 * interface/kernel/path-a-oracle.mts
 *
 * AwesomeOs Path A1 Oracle — Real 1-to-1 Arch Linux + Hyprland Omarchy 4.5.0 Desktop
 * managed cleanly inside central `.awesome-oci/blobs/sha256/` CAS (zero external
 * installer, zero dependency on `distributions/try-omarchy-windows`).
 *
 * Usage:
 *   node interface/kernel/path-a-oracle.mts --plan
 *   node interface/kernel/path-a-oracle.mts --fetch
 *   node interface/kernel/path-a-oracle.mts --boot [--ram=8192] [--cpus=8] [--share=.] [--fullscreen] [--gpu=sw|virgl|venus]
 */
import { createHash } from 'node:crypto';
import { createReadStream, createWriteStream, renameSync, statSync } from 'node:fs';
import { pipeline } from 'node:stream/promises';
import { constants as zlibConstants, createZstdDecompress } from 'node:zlib';
import {
  dirOf,
  dirname,
  execFileSync,
  existsSync,
  join,
  mkdirSync,
  resolve,
  spawn,
} from '../stealify-lang/host-node.mts';

interface PinnedArtifact {
  readonly id: 'winq' | 'kernel' | 'initrd' | 'rootfsZst';
  readonly name: string;
  readonly url: string;
  readonly sha256: string;
  readonly bytes: number;
}

const RELEASE = 'v0.15.0';
const BASE_URL = `https://github.com/omacom/try-omarchy-windows/releases/download/${RELEASE}`;

const ARTIFACTS: readonly PinnedArtifact[] = [
  {
    id: 'winq',
    name: 'winq-emu-alpha10-portable.zip',
    url: `${BASE_URL}/winq-emu-alpha10-portable.zip`,
    sha256: '835d3b16697aa60b257f233d2de95ced47ee866ddd6aeef97b302fa336e46d57',
    bytes: 83482247,
  },
  {
    id: 'kernel',
    name: 'vmlinuz-linux',
    url: `${BASE_URL}/vmlinuz-linux`,
    sha256: '3133feb3561a13a58b8a585aedca7637823100237c2c0bc819484ef4f4b3064a',
    bytes: 17248768,
  },
  {
    id: 'initrd',
    name: 'initramfs-linux.img',
    url: `${BASE_URL}/initramfs-linux.img`,
    sha256: 'a2a0bf0fb23b5f8e9a934ef0736ea87b09291f41b5fa84e5683916894e0ef216',
    bytes: 341121862,
  },
  {
    id: 'rootfsZst',
    name: 'rootfs.ext4.zst',
    url: `${BASE_URL}/rootfs.ext4.zst`,
    sha256: '0530ebb6fdfd7aea504cd728f62f2fcf7b61c96b0fc61b9a2f1497e7228c8cd1',
    bytes: 1890468341,
  },
];

const KERNEL_CMDLINE =
  'root=/dev/vda rw rootwait console=ttyS0 loglevel=4 ' +
  'systemd.show_status=false rd.systemd.show_status=false mitigations=off ' +
  'nowatchdog omarchy.qemu=1 vt.global_cursor_default=0 video=1600x900';

const HERE = dirOf(import.meta.url);
const REPO_ROOT = resolve(HERE, '..', '..');
const OCI_CAS = join(REPO_ROOT, '.awesome-oci');
const BLOBS_DIR = join(OCI_CAS, 'blobs', 'sha256');
const WINQ_DIR = join(OCI_CAS, 'images', 'winq-emu-v0.15.0');
const GUEST_DIR = join(OCI_CAS, 'images', 'omarchy-4.5.0');
const ROOTFS_RAW = join(GUEST_DIR, 'rootfs.ext4');

const blobPath = (a: PinnedArtifact): string => join(BLOBS_DIR, a.sha256);

async function sha256File(filePath: string): Promise<string> {
  const hash = createHash('sha256');
  for await (const chunk of createReadStream(filePath)) {
    hash.update(chunk as Buffer);
  }
  return hash.digest('hex');
}

function findQemuExe(rootDir: string): string {
  const candidates = [
    join(rootDir, 'qemu-system-x86_64.exe'),
    join(rootDir, 'bin', 'qemu-system-x86_64.exe'),
    join(rootDir, 'winq-emu', 'qemu-system-x86_64.exe'),
    join(rootDir, 'winq-emu-alpha10-portable', 'qemu-system-x86_64.exe'),
  ];
  for (const c of candidates) {
    if (existsSync(c)) return c;
  }
  return candidates[0];
}

async function fetchAll(): Promise<void> {
  mkdirSync(BLOBS_DIR, { recursive: true });
  mkdirSync(WINQ_DIR, { recursive: true });
  mkdirSync(GUEST_DIR, { recursive: true });

  for (const a of ARTIFACTS) {
    const dst = blobPath(a);
    if (existsSync(dst)) {
      console.log(`[path-a-oracle] CAS HIT  ${a.name} (${(a.bytes / 1048576).toFixed(1)} MB)`);
      continue;
    }
    const tmp = `${dst}.part`;
    console.log(`[path-a-oracle] FETCH    ${a.name} (${(a.bytes / 1048576).toFixed(1)} MB) -> ${dst}`);
    execFileSync('curl.exe', ['-fL', '--retry', '3', '--progress-bar', '-C', '-', '-o', tmp, a.url], {
      stdio: 'inherit',
    });
    console.log(`[path-a-oracle] VERIFY   sha256(${a.name})...`);
    const got = await sha256File(tmp);
    if (got !== a.sha256) {
      throw new Error(`SHA-256 mismatch for ${a.name}: got ${got}, want ${a.sha256}`);
    }
    renameSync(tmp, dst);
    console.log(`[path-a-oracle] VERIFIED ${a.name} -> sha256:${got.slice(0, 16)}...`);
  }

  const qemuExe = findQemuExe(WINQ_DIR);
  if (!existsSync(qemuExe)) {
    const winqBlob = blobPath(ARTIFACTS[0]);
    console.log(`[path-a-oracle] EXTRACT  winq-emu-alpha10-portable.zip -> ${WINQ_DIR}`);
    execFileSync('tar.exe', ['-xf', winqBlob, '-C', WINQ_DIR], { stdio: 'inherit' });
  } else {
    console.log(`[path-a-oracle] READY    ${qemuExe}`);
  }

  if (!existsSync(ROOTFS_RAW)) {
    const zstBlob = blobPath(ARTIFACTS[3]);
    const tmpRaw = `${ROOTFS_RAW}.part`;
    console.log(`[path-a-oracle] DECOMPRESS rootfs.ext4.zst (1.8 GB -> 8.0 GB ext4) via native Node zstd...`);
    await pipeline(
      createReadStream(zstBlob),
      createZstdDecompress({ params: { [zlibConstants.ZSTD_d_windowLogMax]: 31 } }),
      createWriteStream(tmpRaw),
    );
    renameSync(tmpRaw, ROOTFS_RAW);
    const sz = statSync(ROOTFS_RAW).size;
    console.log(`[path-a-oracle] READY    ${ROOTFS_RAW} (${(sz / 1073741824).toFixed(2)} GB)`);
  } else {
    console.log(`[path-a-oracle] READY    ${ROOTFS_RAW}`);
  }
}

function buildQemuArgs(
  ramMb: number,
  cpus: number,
  gpuMode: 'virgl' | 'venus' | 'sw',
  shareDir: string,
  fullscreen: boolean,
): string[] {
  const kernel = blobPath(ARTIFACTS[1]);
  const initrd = blobPath(ARTIFACTS[2]);
  const serialLog = join(GUEST_DIR, 'serial.log');
  const hostmem = Math.max(2048, Math.min(4096, Math.floor(ramMb / 2))) * 1024 * 1024;
  const render = gpuMode === 'sw' ? 'cpu' : 'gpu';

  const base: string[] = [
    '-machine', 'q35,accel=whpx',
    '-smp', String(cpus),
    '-m', `${ramMb}M`,
  ];

  if (gpuMode === 'sw') {
    base.push(
      '-cpu', 'host',
      '-vga', 'none',
      '-device', 'virtio-gpu-pci,id=gpu0',
      '-display', 'sdl,gl=off,show-cursor=off',
    );
  } else {
    const dev =
      gpuMode === 'venus'
        ? `virtio-vga-gl,blob=on,hostmem=${hostmem},venus=on`
        : `virtio-vga-gl,blob=on,hostmem=${hostmem}`;
    base.push(
      '-cpu', 'host',
      '-device', dev,
      '-display', 'sdl,gl=on,show-cursor=off',
    );
  }

  const extra: string[] = [];
  if (shareDir) {
    const absShare = resolve(shareDir).replace(/,/g, ',,');
    extra.push('-virtfs', `local,path=${absShare},mount_tag=hostshare,security_model=none`);
  }
  if (fullscreen) {
    extra.push('-full-screen');
  }

  return [
    ...base,
    '-serial', `file:${serialLog}`,
    '-drive', `file=${ROOTFS_RAW},format=raw,if=virtio`,
    '-kernel', kernel,
    '-initrd', initrd,
    '-append', `${KERNEL_CMDLINE} tryomarchy.render=${render}`,
    '-device', 'virtio-keyboard-pci',
    '-device', 'virtio-tablet-pci',
    '-device', 'virtio-net-pci,netdev=n0,romfile=',
    '-netdev', 'user,id=n0',
    '-device', 'virtio-rng-pci',
    '-audiodev', 'sdl,id=snd',
    '-device', 'virtio-sound-pci,audiodev=snd',
    '-global', 'ICH9-LPC.disable_s3=1',
    '-global', 'ICH9-LPC.disable_s4=1',
    '-name', 'AwesomeOs — Omarchy 4.5.0 (WHPX)',
    ...extra,
    '-no-reboot',
  ];
}

const args = process.argv.slice(2);
const doFetch = args.includes('--fetch');
const doBoot = args.includes('--boot');
const fullscreen = args.includes('--fullscreen');
let ramMb = 8192;
let cpus = 8;
let gpuMode: 'virgl' | 'venus' | 'sw' = 'sw';
let shareDir = '';

for (const a of args) {
  if (a.startsWith('--ram=')) ramMb = Math.max(2048, Number(a.slice(6)) || 8192);
  else if (a.startsWith('--cpus=')) cpus = Math.max(2, Number(a.slice(7)) || 8);
  else if (a.startsWith('--share=')) shareDir = a.slice(8);
  else if (a.startsWith('--gpu=')) {
    const g = a.slice(6);
    if (g === 'venus' || g === 'virgl' || g === 'sw') gpuMode = g;
  }
}

if (doFetch) {
  await fetchAll();
}

const qemuExe = findQemuExe(WINQ_DIR);

if (doBoot) {
  for (const a of ARTIFACTS) {
    if (!existsSync(blobPath(a))) {
      console.error(`[path-a-oracle] FAIL: missing CAS blob ${a.name}. Run with --fetch first.`);
      process.exit(1);
    }
  }
  if (!existsSync(qemuExe) || !existsSync(ROOTFS_RAW)) {
    console.error('[path-a-oracle] FAIL: image not materialized. Run with --fetch first.');
    process.exit(1);
  }
  const qArgs = buildQemuArgs(ramMb, cpus, gpuMode, shareDir, fullscreen);
  console.log(`[path-a-oracle] BOOTING Real Arch Linux + Hyprland Omarchy 4.5.0 (${ramMb}MB RAM, ${cpus} vCPU, gpu=${gpuMode})`);
  console.log(`  qemu   : ${qemuExe}`);
  console.log(`  rootfs : ${ROOTFS_RAW}`);
  if (shareDir) console.log(`  share  : ${resolve(shareDir)} -> mount -t 9p -o trans=virtio hostshare /mnt/host`);
  console.log(`  log    : ${join(GUEST_DIR, 'serial.log')}`);
  const child = spawn(qemuExe, qArgs, {
    cwd: dirname(qemuExe),
    stdio: 'inherit',
  });
  child.on('exit', (code) => process.exit(code ?? 0));
} else {
  console.log(`[path-a-oracle] Omarchy 4.5.0 (${RELEASE}) Pinned OCI CAS Plan (${OCI_CAS})`);
  for (const a of ARTIFACTS) {
    const hit = existsSync(blobPath(a));
    console.log(`  [${hit ? 'CACHED ' : 'MISSING'}] ${a.name.padEnd(32)} ${(a.bytes / 1048576).toFixed(1).padStart(6)} MB  sha256:${a.sha256.slice(0, 16)}...`);
  }
  console.log(`  [${existsSync(qemuExe) ? 'READY  ' : 'PENDING'}] qemu   : ${qemuExe}`);
  console.log(`  [${existsSync(ROOTFS_RAW) ? 'READY  ' : 'PENDING'}] rootfs : ${ROOTFS_RAW}`);
  console.log('[path-a-oracle] Next:');
  console.log('  1. node interface/kernel/path-a-oracle.mts --fetch');
  console.log('  2. node interface/kernel/path-a-oracle.mts --boot');
}
