# StealifyLang — Zero-Bloat C++20 Subset & TypeScript Facade

Structured so every outer entry reads like a short book while focused building blocks live in `src/`:

- **Outer C++20 entry:** [`stealify.hpp`](./stealify.hpp) → joins [`src/policy.hpp`](./src/policy.hpp) (`stealify::Policy`, monotonic meet `&`, admissibility gate) and [`src/wedge.hpp`](./src/wedge.hpp) (`stealify::CapSet<N>`, compile-time disjoint `consteval operator^`).
- **Outer JS/TS entry:** [`index.mts`](./index.mts) → joins [`src/types.mts`](./src/types.mts) and [`src/addon-loader.mts`](./src/addon-loader.mts) over [`b8g-abi.node`](../core/b8g-kernel/nodejs/nodejs.md) (zero `tsc`, zero `node-gyp`, zero `node_modules`).
- **Reference component & live test:** [`src/stealify-demo.cpp`](./src/stealify-demo.cpp) and [`stealify-test.mts`](./stealify-test.mts).

## Build & Run

```powershell
$cc   = "E:\awesome-os-repositorys\compiler\out\oci\bin\b8g-cc.exe"
$incK = "-IE:\awesome-os-repositorys\kernel"
$incS = "-IE:\awesome-os-repositorys\sysroot\include"

# 1. Build native b8g-abi.node addon (zero node-gyp)
& $cc --b8g-component -std=c11 -O2 -Wall -Wextra -Wpedantic -Werror $incK `
  interface\core\b8g-kernel\nodejs\b8g-abi-node.c `
  -o interface\core\b8g-kernel\nodejs\b8g-abi.node

# 2. Build StealifyLang C++20 component & auto-emit runtime-agnostic .mts in one command
& $cc --b8g-c++ --b8g-component -std=c++20 -fno-exceptions -fno-rtti -O2 `
  -Wall -Wextra -Wpedantic -Werror $incK $incS `
  --b8g-module=stealify_demo `
  --b8g-emit-mts=interface\stealify-lang\.awesome-oci\stealify_demo.gen.mts `
  interface\stealify-lang\src\stealify-demo.cpp `
  -o interface\stealify-lang\stealify-demo.dll

# 3. Run erasable TypeScript facade directly in Node.js
node interface\stealify-lang\stealify-test.mts
```
