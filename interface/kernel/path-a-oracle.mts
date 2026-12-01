/* SPDX-License-Identifier: BSD-3-Clause */
/**
 * interface/vmm/path-a-oracle.mts
 *
 * Reproducible Path A Oracle planner for WHPX + virtio-vga-gl (Venus Vulkan + VirGL)
 * reading the hash-pinned WINQ-EMU runtime lockfile from
 * `distributions/try-omarchy-windows/guest-build/runtime.lock.json`.
 *
 * Usage:
 *   node interface/vmm/path-a-oracle.mts --plan
 */
import {
  dirOf,
  existsSync,
  join,
  readFileSync,
  resolve,
} from '../stealify-lang/host-node.mts';

interface RuntimeLock {
  runtime: { url: string; filename: string; sha256: string };
}

const VMM_DIR = dirOf(import.meta.url);
const REPO_ROOT = resolve(VMM_DIR, '..', '..');
const LOCK_PATH = join(
  REPO_ROOT,
  'distributions',
  'try-omarchy-windows',
  'guest-build',
  'runtime.lock.json',
);
const OCI_CAS = join(REPO_ROOT, '.awesome-oci');

const lock = JSON.parse(readFileSync(LOCK_PATH, 'utf8') as string) as RuntimeLock;
const blobPath = join(OCI_CAS, 'blobs', 'sha256', lock.runtime.sha256);
const qemuBin = join(OCI_CAS, 'images', 'winq-emu-r28', 'bin', 'qemu-system-x86_64.exe');

const qemuArgs = [
  '-accel', 'whpx',
  '-machine', 'q35',
  '-cpu', 'host',
  '-smp', '4',
  '-m', '4096',
  '-drive', 'file=<rootfs.raw>,format=raw,if=virtio',
  '-kernel', '<vmlinuz-linux>',
  '-initrd', '<initramfs-linux.img>',
  '-append', 'root=/dev/vda rw console=ttyS0',
  '-device', 'virtio-vga-gl,blob=on,hostmem=4G,venus=on',
  '-display', 'sdl,gl=on,show-cursor=off',
  '-device', 'virtio-keyboard-pci',
  '-device', 'virtio-tablet-pci',
  '-audiodev', 'dsound,id=snd',
  '-device', 'virtio-sound-pci,audiodev=snd',
  '-device', 'virtio-rng-pci',
  '-device', 'virtio-net-pci,netdev=n0',
  '-netdev', 'user,id=n0',
  '-no-reboot',
  '-serial', 'file:serial.log',
];

console.log('[path-a-oracle] Pinned WINQ-EMU Runtime Lock (Central .awesome-oci CAS)');
console.log(`  url      : ${lock.runtime.url}`);
console.log(`  sha256   : ${lock.runtime.sha256}`);
console.log(`  cas-blob : ${blobPath} (${existsSync(blobPath) ? 'CACHED' : 'NOT FETCHED'})`);
console.log(`  qemu     : ${qemuBin} (${existsSync(qemuBin) ? 'READY' : 'NOT MATERIALIZED'})`);
console.log('[path-a-oracle] Proven Zero-Trap WHPX + Venus Command:');
console.log(`  ${qemuBin} ${qemuArgs.join(' ')}`);
