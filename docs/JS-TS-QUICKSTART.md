# JS & TypeScript Quickstart — StealifyLang & `.b8g` in Node.js

Write and run native B8G code directly from JavaScript / TypeScript with **zero `node-gyp`, zero `node_modules`, zero `tsc`, and zero hand-written `.d.ts` files**.

---

## 1. Zero-LLVM Start: Inline StealifyLang with ``b8g`...` ``

Compile and run StealifyLang inline on the in-process Tier-1 x86_64 W^X JIT (`holo-jit.dll`) — **zero `node:*` imports, zero C, zero LLVM, `< 0.01 ms` cache hit**:

```ts
import { b8g } from '../../interface/stealify-lang/src/b8g-tag.mts';

const addScaled = b8g`
  export function addScaled(a: u64, b: u64): u64 {
    return (a + b) * 2;
  }
`;
addScaled(10, 11); // => 42
```

Run the full example directly in Node.js (22+ / 26+):
```powershell
node docs\examples\js-b8g-template.mts
```

---

## 2. Compile Any `.mts` to `.b8g` & Boot Anywhere

Compile a StealifyLang module into a self-contained **`.b8g`** Volume/Executable, inspect its content-typed entries (`bin` / `txt` / `exe` / `vol`), and boot it on host, `wslc`/Docker, or bare-metal UEFI:

```powershell
$bin = "E:\awesome-os-repositorys\compiler\out\oci\bin"

# Compile directly to .b8g (0 C, 0 LLVM)
& "$bin\stealify-compile.exe" sysroot\policy.mts out\policy.b8g
& "$bin\b8g-ls.exe" out\policy.b8g

# Or build a flat OCI 1.1 CAS directory and execute via Tier-1 JIT
& "$bin\b8g-compile.exe" --target=b8g-b8g sysroot\policy.mts --module=b8g_policy --out=out\policy-oci
& "$bin\b8g-ls.exe" out\policy-oci
& "$bin\holo-run.exe" out\policy-oci policyAllowsCaps 7 5
# => 1
```

See [`docs/LIFECYCLE-AND-BOOT-GUIDE.md`](./LIFECYCLE-AND-BOOT-GUIDE.md) for the full 30-second `b8g-boot` walkthrough (`--libcontainer` for `wslc`/Docker and `--uefi` for Hyper-V).

---

## 3. Inline Native C++20 with ``cc`...` `` (When You Need C/C++)

When you want inline C11/C++20 compiled once per unique source and cached by SHA-512 in CAS:

```ts
import { cc } from '../../interface/stealify-lang/index.mts';
const makeScaler = (factor: number) => cc<(x: number) => number>`
  int64_t scale(int64_t x) { return x * ${factor}; }
`;
makeScaler(3)(14); // => 42
```

See [`docs/examples/js-cc-template.mts`](./examples/js-cc-template.mts).

---

## 4. Consuming Native C/C++ Components via `b8g-boot-node` (`b8g-abi.node`)

For existing C11 / C++20 libraries exporting `COMPONENT_MODULE(name, init_fn)`:

1. **Compile & auto-emit runtime-agnostic `.mts`** (contains zero `node:*` imports; binds via `globalThis.__b8g_load`):
   ```powershell
   $bin = "E:\awesome-os-repositorys\compiler\out\oci\bin"
   & "$bin\b8g-compile.exe" interface\stealify-lang\src\stealify-demo.cpp `
     --module=stealify_demo `
     --out=interface\stealify-lang\.awesome-oci\stealify-demo
   ```
2. **Boot inside Node.js (`b8g-boot-node`):**
   ```ts
   import { registerB8gNodeHost } from '../../interface/core/b8g-kernel/nodejs/register.mts';

   registerB8gNodeHost({
     libraries: { stealify_demo: 'interface/stealify-lang/stealify-demo.dll' },
   });

   const { StealifyDemo, add, greet } = await import(
     '../../interface/stealify-lang/.awesome-oci/stealify-demo/stealify_demo.mts'
   );
   console.log(new StealifyDemo().add(40, 2), add(20, 22), greet('nodejs'));
   ```

See [`docs/examples/js-consume-native.mts`](./examples/js-consume-native.mts) and [`HOW-TO-BUILD-NODE-ADDONS.md`](./HOW-TO-BUILD-NODE-ADDONS.md).
