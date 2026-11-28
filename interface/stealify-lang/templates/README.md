# StealifyLang Canonical Modules & Templates

Zero-duplication index of the five canonical StealifyLang (`.mts`) modules replacing the most frequently duplicated C/C++ patterns across `sysroot/`, `kernel/`, `compiler/`, and `interface/`:

| Canonical Module | Replaces C/C++ Duplication In | Key Exports |
| :--- | :--- | :--- |
| [`sysroot/policy.mts`](../../../sysroot/policy.mts) | `sysroot/src/policy-*.h`, `policy.hpp`, `oci-run.h` | `policyMeetMask`, `policyAllowsCaps`, `policyAdmissible` |
| [`compiler/holo-compiler/holo-index.mts`](../../../compiler/holo-compiler/holo-index.mts) | `holo-index.bin` | `initHeader`, `isValidHeader`, `entryOffset`, `poolBoundsOk`, `entryCompare`, `bsearchMid`, `shouldStampBinaryIndex` |
| [`compiler/holo-compiler/holo-gate.mts`](../../../compiler/holo-compiler/holo-gate.mts) | `holo-compiler.c`, `oci-build.h`, `oci-run.h` | `classifyArtifact`, `gateRebuildPlan`, `guardVerdict` |
| [`abi-negotiator.mts`](./abi-negotiator.mts) | `b8g-abi.h`, `b8g-abi.hpp`, `b8g-abi-node.c` | `vtableCompatible`, `descriptorCompatible` |
| [`quaternion-lock.mts`](./quaternion-lock.mts) | `b8g-isa.h`, `b8g-cpu.c` | `quatNormSq`, `quatMulW`, `quatIsUnit` |

Every module runs **directly in Node.js** as erasable TypeScript, compiles via **`holo-build`** to a verified OCI 1.1 container + idiomatic JS/TS class, and compiles via **`stealify-cc --target=b8g-b8g`** to zero-C native `b8g-b8g` ISA instructions.
