# How to Build Zero-Dependency Node.js Addons with `b8g-cc`

Build native `.node` addons and call C11 / StealifyLang C++20 components from Node.js on AwesomeOs — **zero `node-gyp`, zero `node_modules`, zero `node.lib`, zero `.d.ts`**.

## 1. Build `b8g-abi.node` Once

```powershell
$cc = "E:\awesome-os-repositorys\compiler\out\oci\bin\b8g-cc.exe"

& $cc --b8g-component -std=c11 -O2 -Wall -Wextra -Wpedantic -Werror `
  interface\core\b8g-kernel\nodejs\b8g-abi-node.c `
  -o interface\core\b8g-kernel\nodejs\b8g-abi.node
```

## 2. Write a Clean Native Component

Using [`interface/stealify-lang/stealify.hpp`](../interface/stealify-lang/stealify.hpp), functions register with compile-time type deduction:

```cpp
#include "../stealify.hpp"

int64_t add(int64_t a, int64_t b) { return a + b; }

STEALIFY_MODULE(my_math, mod) {
  mod.constant("version", 1);
  mod.fn<add>("add");
}
```

## 3. Compile & Auto-Emit Its Runtime-Agnostic `.mts` in One Command

```powershell
& $cc --b8g-c++ --b8g-component -std=c++20 -fno-exceptions -fno-rtti -O2 `
  -Wall -Wextra -Wpedantic -Werror `
  --b8g-module=stealify_demo `
  --b8g-emit-mts=interface\stealify-lang\.awesome-oci\stealify_demo.gen.mts `
  interface\stealify-lang\src\stealify-demo.cpp `
  -o interface\stealify-lang\stealify-demo.dll
```

## 4. Consume Directly in Node.js

```ts
import { registerB8gNodeHost } from '../interface/core/b8g-kernel/nodejs/register.mts';

registerB8gNodeHost({
  libraries: { stealify_demo: 'interface/stealify-lang/stealify-demo.dll' },
});

const { version, add, greet } = await import(
  '../interface/stealify-lang/.awesome-oci/stealify_demo.gen.mts'
);
console.log(version, add(40, 2), greet('nodejs'));
```

See the full runnable example in [`examples/js-consume-native.mts`](./examples/js-consume-native.mts).
