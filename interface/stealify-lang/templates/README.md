# StealifyLang Canonical Modules & Templates

Zero-duplication index of the five canonical StealifyLang (`.mts`) modules replacing the most frequently duplicated C/C++ patterns across `sysroot/`, `kernel/`, `compiler/`, and `interface/`:

| Canonical Module | Replaces C/C++ Duplication In | Key Exports |
| :--- | :--- | :--- |
| [`sysroot/lattice.mts`](../../../sysroot/lattice.mts) | `sysroot/src/lattice-*.h`, `lattice.hpp`, `oci-run.h` | `latticeMeetMask`, `latticeAllowsCaps`, `latticeAdmissible` |
| [`compiler/b8g-build/b8g-index.mts`](../../../compiler/b8g-build/b8g-index.mts) | `volume.b8g` | `initHeader`, `isValidHeader`, `entryOffset`, `poolBoundsOk`, `entryCompare`, `bsearchMid`, `shouldStampBinaryIndex` |
| [`compiler/b8g-build/b8g-gate.mts`](../../../compiler/b8g-build/b8g-gate.mts) | `b8g-build.c`, `oci-build.h`, `oci-run.h` | `classifyArtifact`, `gateRebuildPlan`, `guardVerdict` |
| [`abi-negotiator.mts`](./abi-negotiator.mts) | `b8g-abi.h`, `b8g-abi.hpp`, `b8g-abi-node.c` | `vtableCompatible`, `descriptorCompatible` |
| [`quaternion-lock.mts`](./quaternion-lock.mts) | `b8g-isa.h`, `b8g-cpu.c` | `quatNormSq`, `quatMulW`, `quatIsUnit` |

Every module runs **directly in Node.js** as erasable TypeScript and builds via **`stealify-build`** / **`b8g-build`** into a verified `.b8g` Volume or OCI 1.1 Container.
