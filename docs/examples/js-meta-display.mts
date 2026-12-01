/* SPDX-License-Identifier: BSD-3-Clause */
/**
 * docs/examples/js-meta-display.mts
 *
 * ONE declarative `<b8g-surface>` template rendered identically across:
 *   1. VT100 (bare-metal serial / UEFI)
 *   2. ANSI256 (truecolor half-block procedural RGBA plasma)
 *   3. Kitty Graphics (`f=32` RGBA APC + Kitty KKP input)
 *   4. Browser Context (`vmm-virtio` / `skia2d` HTML5 `<b8g-*>` + `b8g/display/sectium`)
 *
 * Run: node docs/examples/js-meta-display.mts
 */
import { installStealifyGlobal } from '../../interface/stealify-lang/global-env.mts';
import type { DisplayModeName } from '../../interface/display/sectium-display/display-tag.mts';

/** Procedural 16x4 RGBA gradient (zero external assets). */
function makeProceduralPlasma(w: number, h: number): Uint8Array {
  const buf = new Uint8Array(w * h * 4);
  for (let y = 0; y < h; y++) {
    for (let x = 0; x < w; x++) {
      const i = (y * w + x) * 4;
      buf[i + 0] = Math.floor((x / w) * 255);
      buf[i + 1] = Math.floor(((w - x) / w) * 220);
      buf[i + 2] = Math.floor((y / h) * 255);
      buf[i + 3] = 255;
    }
  }
  return buf;
}

const plasma = makeProceduralPlasma(16, 4);

for (const hostCap of ['vt100', 'ansi256', 'kitty', 'vmm-virtio'] as DisplayModeName[]) {
  const { display } = installStealifyGlobal(hostCap);
  const frame = display`
    <b8g-surface mode="vmm-virtio">
      <b8g-box title="AwesomeOs Meta-Display (${hostCap})" width="54">
        <b8g-text bold>Declarative HTML5 + Terminal + GPU Unified</b8g-text>
        <b8g-canvas width="16" height="4" pixels=${plasma} />
        <b8g-viewport backend="vmm-virtio" ref="b8g/display/sectium" />
      </b8g-box>
    </b8g-surface>
  `;
  console.log(`\n=== HOST CAP: ${hostCap} => active=${frame.activeMode} target=${frame.target} input=${frame.inputProtocol} ===`);
  console.log(hostCap === 'kitty' ? `[kitty APC payload: ${frame.output.length} bytes]` : frame.output);
}
