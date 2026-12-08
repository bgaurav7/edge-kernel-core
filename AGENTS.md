# Agent Guide

## Project Summary

EdgeKernel is a cross-platform, on-device agent SDK targeting Android (Kotlin/JNI), iOS/macOS (Swift xcframeworks), and standalone C++. All public API is declared in LimeIDL (`.lime`) files; Gluecodium 14.1.1 generates every platform binding automatically — no hand-written JNI or Objective-C glue. Native modules: `EdgeKernelCore` (contracts + Gluecodium COMMON runtime), `EdgeKernelMemory`, `EdgeKernelAiRuntime` (sessions, scheduler, governance, orchestration — merged into Core on mobile), and `EdgeKernelAI` (LiteRT-LM backend). The orchestration SDK (`edge-kernel` sibling repo) wraps connectors with agents and Tier-2 runtime helpers.

---

## Repository Map

```
edge-kernel-core/
├── idl/                        # LimeIDL — the versioned public API contract. API changes start here.
│   ├── memory/Memory.lime, MemoryStore.lime
│   ├── runtime/                # InferenceRuntime, InferenceSession, RuntimeDiagnostics
│   ├── ai/*.lime (connectors), ai/litertlm/LiteRtLm.lime
│   └── types/ai/, types/memory/, types/runtime/
├── src/                        # Hand-written C++ implementations
│   ├── core/kernel/            # EdgeKernelCore: EdgeKernelImpl.cpp
│   ├── memory/inmemory/        # EdgeKernelMemory: MemoryImpl.cpp (uses fmt)
│   ├── ai/runtime/             # EdgeKernelAiRuntime: sessions, scheduler, governance, orchestration
│   └── ai/litertlm/            # EdgeKernelAI: LiteRT-LM backend adapter
├── platforms/
│   ├── android/                # Gradle multi-module: produces .aar per library
│   ├── ios/                    # CMake builds xcframeworks; EdgeKernel*/Package.swift SPM wrappers
│   └── standalone/             # CMake CLI: src/main.cpp using cxxopts
├── test/                       # doctest suite — CMake subproject covering all three libraries
├── cmake/                      # CPM.cmake bootstrap, tools.cmake (sanitizers/ccache), plist template
├── docs/                       # Doxygen + m.css docs; GenerateDocs CMake target
├── external/                   # Reference only — gluecodium-calculator example + Xcode stub. NOT built.
├── samples/
│   ├── android/                # Kotlin demo app; Maven Local AARs (make platform a)
│   ├── ios/                    # SwiftUI demo; depends on platforms/ios/EdgeKernel*/Package.swift
│   └── shared/                 # Cross-platform harness data: flow JSON configs, EdgeMMEval fixtures
├── scripts/set-version.py      # Bumps semver in all four locations atomically
├── scripts/run-sample-android.sh
├── scripts/run-sample-ios.sh   # Invoked by make dev i (after make platform i)
├── CMakeLists.txt              # Root: defines all three C++ library targets + CPM dependencies
├── Makefile                    # dev, platform (short a/i), format (short c/f), test, docs, …
└── requirements.txt            # Python tooling: clang-format 14.0.6, cmake-format, jinja2, Pygments
```

---

## Backend Behaviour — LiteRT-LM (src/ai/litertlm/)

Effective after Phase 4 orchestration migration:

| Accelerator (caller sets) | Android        | macOS (Metal)  | Linux / Windows | Embedded |
|---------------------------|----------------|----------------|-----------------|----------|
| `CPU`                     | CPU            | CPU            | CPU             | CPU      |
| `GPU`                     | GPU (OpenCL)   | GPU (Metal)    | CPU (no-op)     | CPU      |
| `NPU`                     | NPU            | CPU (no-op)    | CPU (no-op)     | CPU      |
| `AUTO`                    | GPU → CPU †    | GPU → CPU †    | CPU             | CPU      |

† AUTO resolves to GPU on Android and macOS. If GPU engine creation fails and
`allowFallback = true` (the default in AiSettings), the orchestrator retries
with CPU automatically on ALL platforms (not macOS-only).

### Android GPU requirements
GPU on Android requires `libOpenCL.so` at runtime. Both AndroidManifest.xml
files (library + sample) declare it with `android:required="false"` so the
app installs on non-OpenCL devices; the orchestrator falls back to CPU on those.

**Emulator / AVD:** `GpuHealthState::androidGpuPoisoned` is set at initialization
from `ro.kernel.qemu`, `ro.hardware` (goldfish/ranchu), etc. AUTO/GPU/NPU
requests are downgraded to CPU before engine creation (WebGPU+SwiftShader
otherwise passes creation but fails in `top_p_cpu_sampler`). Apps keep using
`AUTO`; no sample-level backend guards required.

### Known incompatible chipsets
Samsung Exynos with ANGLE-CL (e.g. Xclipse 960) can fail at GPU kernel compilation.
`GpuHealthState::recordInferenceGpuFailure` poisons GPU after such failures; with
`allowFallback = true` the backend chain retries on CPU. Do not add sample-level
backend guards — handle in native runtime.

### Public runtime API (Tier 1 vs Tier 2)

Declared in `idl/runtime/` and `idl/ai/litertlm/LiteRtLm.lime`:

| Tier | Entry points | Session ownership |
|------|--------------|-------------------|
| **Tier 1** | `LiteRtLm.makeChatCompletion(modelPath, settings)` (+ text/embed) | Runtime / connector — no `InferenceSession` in app code |
| **Tier 2** | `EdgeKernelRuntime.getRuntime()` → `createSession(modelPath, options)` → `LiteRtLm.makeChatCompletion(session, settings)` | Caller — must `close()` the session |

Tier 3 (`RuntimeDiagnostics`, snapshots, metrics) is read-only observability via `InferenceRuntime.diagnostics`. Internal types (`SessionCoordinator`, `ModelOrchestrator`, `GpuHealthState`) stay in `src/ai/runtime/` and are not Lime-exported.

Orchestration SDK (`edge-kernel` repo) adds Kotlin/Swift helpers (`withSession`, `SessionHandle`) on top of Tier 2; samples in this repo call factories directly.

### C++ namespace aliases (litertlm)
At the start of `namespace edgekernel::litertlm {` (or the test’s namespace block), declare `namespace ai = ::edgekernel::core::ai;` and use `ai::` for Gluecodium AI types. For internal impl headers, also `namespace litertlm = ::edgekernel::litertlm;`. Do not spell out `edgekernel::core::ai::` in new litertlm code. Factory entry points remain `ai::litertlm::LiteRtLm::…` (nested Gluecodium namespace).

---

## How to Read This Codebase

### Entry Points

| Platform | File |
|---|---|
| Memory C++ impl | `src/memory/inmemory/MemoryImpl.cpp` |
| Runtime facade (Gluecodium bridge) | `src/ai/runtime/facade/RuntimeFacade.cpp` |
| LiteRT-LM connector C++ impl | `src/ai/litertlm/LiteRtLmChatCompletion.cpp` |
| Standalone CLI | `platforms/standalone/src/main.cpp` |
| iOS SwiftUI demo | `samples/ios/EdgeKernelBench/EdgeKernelApp.swift` |
| Android app | `samples/android/app/src/main/kotlin/io/github/bgaurav7/edgekernel/bench/MainActivity.kt` |
| Android library usage example | `samples/android/.../ui/home/HomeViewModel.kt` |
| Android test registry | `samples/android/.../ui/TestRegistry.kt` |
| iOS test registry | `samples/ios/EdgeKernelBench/UI/TestRegistry.swift` |
| Model path resolution (both platforms) | `samples/android/.../harness/ModelPathResolver.kt`, `samples/ios/.../Harness/ModelPathResolver.swift` |
| C++ unit tests | `test/memory/inmemory/memory.cpp`, `test/ai/litertlm/LiteRtLmConnectorTest.cpp`, `test/main.cpp` |

### Key Abstractions

**1. LimeIDL (`.lime` files)** — single source of truth for the public API. Every class, method, enum, and return type is declared here. Gluecodium reads these and generates C++ abstract headers + Kotlin + Swift bindings. Changing behavior or signatures requires changing `.lime` first.

**2. Gluecodium code generation** — runs during CMake configure as a JVM tool resolved from Maven Local (`com.here.gluecodium:gluecodium:14.1.1`). Generated output (C++ headers, Kotlin sources, Swift modules) lives only in the CMake build directory — never checked in. `EdgeKernelCore` uses full generation (`COMMON` runtime + `main`); `EdgeKernelMemory` and `EdgeKernelAI` use `MAIN_ONLY` and depend on `EdgeKernelCore`'s COMMON runtime.

**3. Factory pattern** — every Lime class exposes `static std::shared_ptr<T> make(...)`. This is a Gluecodium requirement for cross-language object lifetime management. Do not change factories to return `unique_ptr` without a coordinated IDL and binding update.

**4. Private implementation in anonymous namespace** — each `*Impl.cpp` defines a `final` class in an anonymous namespace inheriting the generated abstract base. The `make()` factory (in the real `edgekernel::` namespace) returns a `shared_ptr` to the anonymous impl. No hand-written public headers live next to `src/`.

**5. Module dependency chain** — `EdgeKernelCore` owns the Gluecodium COMMON runtime and (on mobile) absorbs `EdgeKernelAiRuntime` object code. `EdgeKernelMemory` and `EdgeKernelAI` link `EdgeKernelCore`. On desktop, `EdgeKernelAI` also links `EdgeKernelAiRuntime` PRIVATE. Build order: `EdgeKernelCore` → `EdgeKernelMemory` / `EdgeKernelAiRuntime` → `EdgeKernelAI`.

**6. Mobile Runtime linking** — On Android/iOS, `EdgeKernelAiRuntime` is an **OBJECT** library (not STATIC) to break the Core↔Runtime CMake cycle. Runtime `.o` files link only into `libEdgeKernelCore.so` / `EdgeKernelCore.framework`. `EdgeKernelAI` uses include + codegen dependencies on mobile, not a second link of Runtime objects (avoids duplicate singletons).

**7. Contract strings (metadata vs wire JSON)** — shared map/JSON keys are declared in Lime under `idl/types/ai/` and generated into every binding. Do not use string literals for these in production code.

| Constant struct | Lime file | Use for |
|---|---|---|
| `MetadataKeys` | `MetadataKeys.lime` | Keys on `ChatMessage.metadata`, `InferenceResult.metadata`, `ModelInfo.attributes` (camelCase wire, e.g. `toolCalls`, `error`) |
| `MetadataValues` | `MetadataValues.lime` | Canonical values for those maps (e.g. `tierRequested`, `valueTrue`) |
| `JsonKeys` | `JsonKeys.lime` | LiteRT/OpenAI **message JSON** field names and type discriminators (e.g. `tool_calls`, `function`, `TYPE_VALUE_FUNCTION`) |
| `LiteRtLmWire.h` | `src/ai/litertlm/` (C++ only) | Wire roles (`model`, `user`, `tool`), Jinja `extra_context` keys, accelerator wire names |

Critical distinction: **`MetadataKeys.TOOL_CALLS` → `"toolCalls"`** (metadata/history) vs **`JsonKeys.TOOL_CALLS` → `"tool_calls"`** (model JSON). New keys: add to `.lime` first, rebuild (`cmake` / `make platform a/i`) so Kotlin/Swift/C++ stay in sync. Bench-only harness keys, EdgeMMEval control tokens (`__SKIP_*`), and demo Info display attrs are intentionally **not** in IDL. See `CONVENTIONS.md` §13.

### Data Flow

```
Caller (Swift / Kotlin / C++)
  └─▶ Gluecodium-generated binding (Swift module / Kotlin + JNI / C++ generated header)
        └─▶ C++ abstract base class  (e.g. edgekernel::memory::inmemory::Memory)
              └─▶ MemoryImpl::greet()  in src/memory/inmemory/MemoryImpl.cpp
                    └─▶ returns std::string
                          └─▶ binding marshals to native type (String / String / std::string)
```

All paths are synchronous in-process calls. No IPC, network, or threading in current implementation.

---

## Build Commands

### Prerequisites

- CMake ≥ 3.14
- JDK (any modern version; `JAVA_HOME` must be set) — required for Gluecodium
- Bazel toolchain on `PATH` (**Bazelisk preferred**) — required for LiteRT-LM builds.
  Ensure a `bazel` command exists as well (iOS xcframework packaging currently
  invokes `bazel` directly).
- `rustc` on `PATH` — required when `EDGEKERNEL_WITH_LITERTLM=ON` (default)
- `curl` or `wget` + `unzip` — required by `scripts/setup-deps.sh` and model download scripts
- Gluecodium published to Maven Local **once** after CPM first downloads it:

  ```bash
  cd "$(find "${CPM_SOURCE_CACHE:-$HOME/.cache/CPM}/gluecodium" -mindepth 2 -maxdepth 2 -type d | head -1)"
  ./gradlew publishToMavenLocal
  ```

- LiteRT-LM sources and headers prepared before LiteRT-enabled builds:

  ```bash
  make setup-deps ai litertlm
  ```

- Model files downloaded before running model-backed flows:

  ```bash
  make download-model              # list available model IDs
  make download-model gemma-4-e2b  # download a specific model (default)
  ```

### Core library + tests

```bash
cmake -S test -B build/test
cmake --build build/test
ctest --test-dir build/test --output-on-failure
```

### Standalone CLI

```bash
make dev
# optional: make dev DEV_ARGS='--help'
```

Or configure manually:

```bash
cmake -S platforms/standalone -B build/standalone
cmake --build build/standalone
./build/standalone/EdgeKernel --help
```

### iOS (xcframeworks + SPM package)

```bash
make platform i
# or: make ios   (forwards to platform i)
```

Or with CMake:

```bash
cmake -S platforms/ios -B build/ios
cmake --build build/ios --target build_xcframeworks
```

Requires Xcode and `JAVA_HOME`. Produces `platforms/ios/XCFrameworks/*.xcframework`.
SPM wrappers under `platforms/ios/EdgeKernel*/` expose `*Kit` library products; see
`CONVENTIONS.md` §7 for link vs `import` rules.

### Android (AAR)

```bash
make platform a
# or: make android   (forwards to platform a)
```

Or `cd platforms/android && ./gradlew publishToMavenLocal` (publishes all three AARs to `~/.m2/repository`). Requires Android SDK with NDK and `JAVA_HOME`.
Also set `ANDROID_NDK_HOME` for LiteRT-LM Bazel Android builds.

### Mobile samples (Simulator / emulator)

```bash
make dev i              # iOS: platform i, then xcodebuild + Simulator + foreground logs
make dev a              # Android: platform a, then APK install + foreground logcat
make dev i m=gemma-3n-e2b   # push a specific model then launch iOS
make dev a m=gemma-3-1b     # push a specific model then launch Android
```

All sample screens (Chat, Vision, Audio, Structured Output, and test configuration screens)
scan `filesDir/litertlm/` (Android) or `Documents/litertlm/` (iOS) at startup and populate
a **Model** dropdown automatically — any model pushed via `m=` appears without a rebuild.

### Running tests

```bash
ctest --test-dir build/test --output-on-failure
# or run per-module binaries (AI tests do not link Memory):
./build/test/EdgeKernelAiTests
./build/test/EdgeKernelMemoryTests
./build/test/EdgeKernelCoreTests
./build/test/EdgeKernelAiIntegrationTests
```

### Format checks

```bash
make format         # check then fix
make lint            # the CI gate: format and static analysis
make format c       # check formatting only
make format f       # apply fixes
```

(`make check-format` / `make fix-format` call the same CMake targets as `format c` / `format f`.)

---

## Rules for Agents

### Always

- Read the full `.lime` file for the relevant module before touching `src/`
- After adding or moving `.lime` files, update the matching `gluecodium_target_lime_sources` list and run `python3 scripts/verify-idl-cmake.py` from `edge-kernel-core/`
- Add every new `*.cpp` to its module's `CMakeLists.txt` `target_sources` — CMake does not auto-discover sources
- Use `snake_case` for all methods overriding Gluecodium-generated abstracts — the generated Kotlin/Swift bindings use this name and cannot be changed independently
- Keep C++ implementation classes `final` and in an anonymous namespace
- Use `if`-chain (not `switch`) for `enum class` values that cross FFI boundaries (see `MemoryImpl.cpp` for the pattern)
- Run `cmake -S test -B build/test && cmake --build build/test && ctest --test-dir build/test` before declaring any C++ change complete
- Before pushing run `make lint` (format and static analysis, the same gate as CI); `make format c` alone checks formatting only
- When bumping the project version use `make set-version VERSION=x.y.z` — it updates all four locations atomically
- In `src/ai/litertlm/` use the `ai` namespace alias (`namespace ai = ::edgekernel::core::ai;`) and `ai::` qualified types — see `CONVENTIONS.md` §3
- Use `MetadataKeys` / `MetadataValues` / `JsonKeys` (and `LiteRtLmWire.h` in C++ litertlm) for contract strings — never raw `"tool_calls"`, `"error"`, `"requested"`, etc. in paths that define the public contract (see `CONVENTIONS.md` §13)

### Never

- Add platform-specific code (Android, iOS, JNI, ObjC) to `src/` or `idl/`
- Introduce a new C++ third-party dependency without adding it via CPM in root `CMakeLists.txt` with a pinned version
- Use exceptions (`try`/`catch`) in C++ implementation code
- Write `// TODO:` without a username — use `// TODO(username): description`
- Modify files under `external/` — they are reference-only, not part of the build
- Use `#pragma once` in hand-written headers (Google style requires include guards; generated headers follow Gluecodium's scheme)
- Rename Kotlin package (`io.github.bgaurav7`) or Swift module names (`EdgeKernel*`) without updating `Package.swift` and all consumer imports
- Check in generated Gluecodium output — it belongs only in the build directory
- Put LiteRT wire JSON keys (`tool_calls`, `content`, …) in `MetadataKeys` — they belong in `JsonKeys`; put metadata map keys in `JsonKeys` when building/parsing model message JSON

---

## Releases

A release is tag-driven and owner-gated: see `docs/RELEASING.md`. Agents never push a release tag, create the `release` environment or secrets, press Publish on Central, or reuse a version number. `scripts/check-version.sh`, `package-swift.sh` and `check-release-package.sh` are safe to run; each has a `scripts/test-*.sh`.

## Platform Boundaries

**Core C++ (`src/core/`, `src/memory/`, `src/ai/`, `idl/`)** — business logic only. No platform SDK calls, no JNI, no Objective-C, no Swift interop. If a capability requires platform access (file I/O, networking, hardware), define a Lime `interface` so the platform layer can inject an implementation.

**Platform layer (`platforms/android/`, `platforms/ios/`)** — build configuration that packages C++ shared libraries as AARs or xcframeworks. Gluecodium generates all JNI+Kotlin and Swift binding code. No hand-written business logic here.

**Samples (`samples/`)** — consume the libraries via platform-idiomatic APIs. May contain platform UI code. Not shipped as library artifacts.

---

## Common Pitfalls

1. **Gluecodium not in Maven Local** — CMake configure will fail with a Gradle resolution error. Run `./gradlew publishToMavenLocal` in the CPM-fetched Gluecodium directory before building any target.

2. **`MAIN_ONLY` modules lack the COMMON runtime** — `EdgeKernelMemory` and `EdgeKernelAI` do not bundle the Gluecodium runtime. Using them without `EdgeKernelCore` linked first causes missing-symbol errors.

3. **Runtime symbols on mobile** — `EdgeKernelAiRuntime` ships inside Core on Android/iOS. Do not link Runtime into both Core and LiteRtLm on mobile; LiteRtLm gets runtime headers via CMake include wiring only.

4. **SPM product name ≠ Swift `import` (iOS)** — Link `EdgeKernelCoreKit`, `EdgeKernelMemoryKit`, `EdgeKernelAIKit`. Use `import EdgeKernelCore` for Core types (no `EdgeKernelCoreKit` module). Use `import EdgeKernelAIKit` / `import EdgeKernelMemoryKit` for connector factories; Gluecodium types may use `import EdgeKernelMemory` / `import EdgeKernelAI` when the Kit product is linked. See `CONVENTIONS.md` §7.

5. **In-source builds are blocked** — CMake aborts with `FATAL_ERROR` if `CMAKE_SOURCE_DIR == CMAKE_BINARY_DIR`. Always configure with `-B build/<subdir>`.

6. **Android 16 KB page size** — all `.so` targets set `-z,max-page-size=16384`. Required for Android 15+. Do not remove this linker flag.

7. **Version lives in four places** — `CMakeLists.txt`, `platforms/android/gradle.properties`, `samples/android/gradle.properties`, iOS `project.pbxproj`. Use `make set-version` to keep them in sync; editing one manually will cause a version mismatch that the test suite will catch at configure time.

8. **`enum class` values crossing FFI** — Kotlin/Swift can pass an integer that does not map to a valid enumerator. Use explicit `if` comparisons with documented defaults, not exhaustive `switch`. See `MemoryImpl.cpp`.

9. **LiteRT-LM toolchain prerequisites** — configure/build fails if Bazelisk/Bazel or Rust are missing (`bazelisk/bazel not found`, `rustc not found`). Install both before `EDGEKERNEL_WITH_LITERTLM=ON` builds.

10. **Android LiteRT-LM requires `ANDROID_NDK_HOME`** — the Bazel bridge validates NDK location/version and fails early if unset or invalid.

---

## Where Changes Are Safe vs Risky

**Safe to modify freely:**
- `src/core/`, `src/memory/**/`, and `src/ai/**/` implementation `.cpp` files — logic, new methods (with a matching Lime change first)
- `test/` — add or change test cases
- `platforms/standalone/src/main.cpp` — CLI behavior
- `docs/` — doc content

**Modify with care:**
- `idl/**/*.lime` — changing method signatures or class names breaks all platform bindings simultaneously; plan the cascade before editing
- `CMakeLists.txt` (root) — controls all three library targets, CPM dependency versions, and Gluecodium version; test all build paths after changes
- `platforms/ios/EdgeKernel*/Package.swift` — product name changes break all Swift `import` statements and Xcode project references
- `platforms/android/gradle/libs.versions.toml` — version pins; verify AGP/Kotlin compatibility before bumping

**Do not modify without human review:**
- `cmake/CPM.cmake` — package manager bootstrap; updates must be tested across all subprojects
- `.github/workflows/ci.yml` — CI gates; changes affect what is validated on every PR
- `scripts/set-version.py` — coordinates version across four files; errors desync version strings project-wide

---

## If You Are Unsure

- **Lime syntax or IDL patterns** → `external/gluecodium-calculator/lime/Calculator.lime` is a comprehensive reference; also see Gluecodium upstream docs
- **Gluecodium CMake API** (`gluecodium_generate`, `gluecodium_target_link_frameworks`) → `src/core/CMakeLists.txt`, `src/memory/inmemory/CMakeLists.txt`, and `src/ai/litertlm/CMakeLists.txt` in this repo; do not invent options
- **Platform-specific build details** → `platforms/ios/CMakeLists.txt`, `platforms/android/EdgeKernelCore/build.gradle.kts`
- **Google style vs Gluecodium conflict** → follow Gluecodium; document the exception in the PR; see `CONVENTIONS.md` §2
- **Metadata vs LiteRT JSON keys** → see `CONVENTIONS.md` §13
- **API surface vs implementation detail** → if it is visible to Kotlin/Swift callers, it belongs in Lime; if it is invisible to bindings, it belongs in C++
- **When in doubt, stop and ask.** Do not invent Gluecodium CMake API or assume generated header paths — consult existing files or upstream docs.
