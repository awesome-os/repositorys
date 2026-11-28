# `interface/display/` — Zero-Node Terminal & UEFI Display Sinks

- [`kitty-sink.mts`](./kitty-sink.mts): Pure-TS Kitty Graphics Protocol (`f=32` RGBA / `f=100` PNG, 4096-byte base64 chunks, zero `Buffer`/`node:*`) and compact 24-bit ANSI half-block (`▀`) fallback.
- [`uefi-tui.mts`](./uefi-tui.mts): Zero-dependency lo-res `80x25` / `640x480` VT100/ANSI AwesomeOs B8G boot & setup console (`renderB8gBootScreen`).
- All modules are strictly `erasableSyntaxOnly: true` and portable across Browser, Workers, Deno, Bun, Node.js, and `b8g-es`.
