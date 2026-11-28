# StealifyLang Masterpiece Templates

Five zero-bloat, reusable StealifyLang (`.mts`) templates that replace the five most frequently duplicated C/C++ patterns across `kernel/`, `sysroot/`, `compiler/`, and `interface/`:

| Template | Replaces C/C++ Duplication In | Key Exports |
| :--- | :--- | :--- |
| [`policy-guard.mts`](./policy-guard.mts) | `sysroot/src/policy-*.h`, `policy.hpp`, `oci-run.h` | `meetMask`, `allowsCaps`, `evaluateGuard` |
| [`ring-task.mts`](./ring-task.mts) | `b8g-abi.h`, `b8g-kernel.c`, `b8g-si.c` | `pendingCount`, `canPush`, `ringIndex`, `drainLimit`, `nextLifecycleAction` |
| [`abi-negotiator.mts`](./abi-negotiator.mts) | `b8g-abi.h`, `b8g-abi.hpp`, `b8g-abi-node.c` | `vtableCompatible`, `descriptorCompatible` |
| [`oci-governor.mts`](./oci-governor.mts) | `holo-compiler.c`, `oci-build.h`, `oci-run.h` | `classifyOciArtifact`, `planRollingRebuild` |
| [`quaternion-lock.mts`](./quaternion-lock.mts) | `b8g-isa.h`, `b8g-cpu.c` | `quatNormSq`, `quatMulW`, `quatIsUnit` |

Every template runs **directly in Node.js** as erasable TypeScript, compiles via **`holo-build`** to a verified OCI 1.1 container + idiomatic JS/TS class, and compiles via **`stealify-cc --target=b8g-b8g`** to zero-C native `b8g-b8g` ISA instructions.
