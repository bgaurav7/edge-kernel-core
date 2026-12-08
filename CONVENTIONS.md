# EdgeKernel — Engineering Conventions

This document defines how code is written and built in this repository. It aligns with the [Google C++ Style Guide](https://google.github.io/styleguide/cppguide.html) except where **Gluecodium**, CMake, or cross-language bindings require otherwise.

---

## 1. Language Standards

| Layer | Standard | Enforced via |
|---|---|---|
| C++ | **C++17** (`EDGEKERNEL_CXX_STANDARD = 17`) | `target_properties(CXX_STANDARD 17)` on every CMake target |
| Kotlin | **Kotlin 2.0.21** | `libs.versions.toml` in `platforms/android/gradle/` |
| Swift | **Swift 6.0 toolchain minimum** (Swift tools version in `Package.swift`) | `swift-tools-version: 6.0` |
| iOS deployment target | **iOS 26.2** (package minimum; the Gemma library needs it) | `platforms/ios/EdgeKernel*/Package.swift` |

Do not use C++20-only features unless `EDGEKERNEL_CXX_STANDARD` is bumped project-wide.

---

## 2. Gluecodium vs Google Style — Explicit Exceptions

Gluecodium generates C++ names and patterns. Treat generated conventions as **authoritative**:

| Topic | Google default | This repo |
|---|---|---|
| Function/method names | `PascalCase` | **`snake_case`** for generated and overriding methods (`greet`, `make`) |
| Factory entry points | — | **`static make(...)`** returning **`std::shared_ptr<T>`** for all Lime classes. Do not switch to `unique_ptr` without an IDL and binding update. |
| Generated headers | Include guards | Gluecodium's scheme applies; **no hand-written public headers** live next to `src/` — includes are `<edgekernel/...>` from the build/install tree |
| File extension | `.cc` / `.hh` | **`.cpp`** for implementations (CMake glob and tooling assume this) |

When Google style and Gluecodium conflict, **follow Gluecodium for the generated surface** and match existing hand-written code style in `src/` for implementation internals.

---

## 3. C++ Code Style (`src/**/*.cpp`)

### Naming

- **Types (classes, structs, enums, aliases):** `PascalCase`
- **Functions and methods:** `snake_case` (follows Gluecodium output; consistent across all `src/` files)
- **Variables and parameters:** `snake_case`
- **Private member variables:** `snake_case_` (trailing underscore)
- **Constants:** `kPascalCase`
- **Macros:** `ALL_CAPS` — avoid unless necessary

### Includes

Every `*.cpp` must include **its generated API header first**, then a blank line, then:
1. C++ standard library headers (`<string>`, `<utility>`, …)
2. Third-party headers (`<fmt/format.h>`, …)
3. Other project headers if any

Never `using namespace std` or any other namespace at **file scope** in headers. Avoid `using namespace` at file scope in `*.cpp`.

**Namespace aliases (LiteRT-LM / AI tests):** In `src/ai/litertlm/**` and LiteRT-related tests, declare once per namespace block:

```cpp
namespace ai = ::edgekernel::core::ai;
namespace litertlm = ::edgekernel::litertlm;  // when using internal connector impl headers
```

Prefer `ai::ChatMessage` over `edgekernel::core::ai::ChatMessage`. Gluecodium factory types under the nested `ai::litertlm` namespace (e.g. `ai::litertlm::LiteRtLm::make_chat_completion`) stay as-is — that is not the implementation namespace `::edgekernel::litertlm`. Use a function-local alias only when a translation unit has no shared outer namespace block.

### Classes and Memory

- Implement Lime classes with a **`final` private implementation class in an anonymous namespace**; the factory (`make()`) in the `edgekernel::` namespace returns `std::make_shared<ImplType>(...)`.
- **No raw owning `new`/`delete`** — use smart pointers and RAII.
- Output parameters: use **non-const pointer** so call sites show `&` explicitly (Google convention).
- Rule of five: if you add non-trivial ownership, follow the rule-of-five/zero.

### Enums and FFI

- For `enum class` values that cross language boundaries (e.g. `LanguageCode`), prefer **explicit `if`-comparisons** over `switch` with a documented default for unknown values. `switch` on a `enum class` that may receive an out-of-range integer from JNI/Swift is unsafe.
- Invalid enumerator values should be caught at the binding layer; defensive C++ checks are not a substitute for correct bindings, but are acceptable as a secondary safety net.

### Exceptions

Do not use `try`/`catch` in hand-written core code. This codebase does not use exceptions. Do not introduce them without explicit team agreement and an assessment of binding implications.

### Formatting

- Style: **Google**, `ColumnLimit: 80`, `Standard: c++17` (see `.clang-format`).
- Enforced by CI: `scripts/lint.sh` fails on any `clang-format` difference under `src/`, `test/`, `platforms/standalone/src/`.
- Run `make lint` before pushing (the same gate as CI); `make format f` applies formatting. Tool versions are pinned in `requirements.txt`; CI installs the same versions from `requirements-lint.txt`, which also pins file hashes.

---

## 4. CMake Conventions

- **No in-source builds** — enforced by `FATAL_ERROR` in root `CMakeLists.txt`. Always configure with `-B build/<subdir>`.
- **Feature flag prefix:** use `EDGEKERNEL_*` for project feature toggles (for example `EDGEKERNEL_WITH_LITERTLM`).
- **LiteRT-LM toolchain expectations:** with `EDGEKERNEL_WITH_LITERTLM=ON` (default), builds require `rustc` plus Bazel tooling (`bazelisk` preferred) on `PATH`; ensure a `bazel` command is available because iOS packaging currently invokes `bazel` directly.
- **LiteRT-LM dependency bootstrap:** run `make setup-deps ai litertlm` before LiteRT-enabled builds; this repo expects pinned LiteRT-LM sources under `third_party/litert_lm/`.
- **Compiler flags on library targets:** use `PRIVATE` for implementation-only flags (e.g. MSVC `/permissive-`) unless consumers must see them.
- **Test-only propagation:** warning flags in `test/CMakeLists.txt` use `PUBLIC` on statically linked library targets so the same strictness applies when tests link them. If adding new consumers of those targets, reconsider propagation vs `PRIVATE`.
- **Dependency management:** use **CPM.cmake** with pinned versions. Do not add `FetchContent` or git submodules. All CPM calls go in the relevant `CMakeLists.txt` with an explicit `VERSION` or `GIT_TAG`.
- **Module dependency order:** `EdgeKernelCore` (full Gluecodium, owns COMMON runtime; absorbs `EdgeKernelAiRuntime` on mobile) → `EdgeKernelMemory` (MAIN_ONLY) and `EdgeKernelAI` (MAIN_ONLY). On desktop, `EdgeKernelAI` links `EdgeKernelAiRuntime` PRIVATE; on Android/iOS, LiteRtLm uses runtime **headers only** (runtime object code lives in Core). Maintain this order when adding modules.
- **Mobile `EdgeKernelAiRuntime`:** OBJECT library on Android/iOS (`src/ai/runtime/CMakeLists.txt`); STATIC on desktop/standalone. Linked into Core only on mobile — do not `target_link_libraries` Runtime into LiteRtLm on mobile.
- **Adding a source file:** add it to `target_sources(LibraryName PRIVATE new_file.cpp)` in the module's `CMakeLists.txt`. CMake does not discover sources automatically.
- **Adding a dependency:** add via CPM in the correct `CMakeLists.txt` with a pinned version; link `PRIVATE` unless consumers need it.

---

## 5. Directory Conventions

| File type | Location |
|---|---|
| Public API contract | `idl/<domain>/<area>/<ClassName>.lime` |
| Runtime public API | `idl/runtime/*.lime`, `idl/types/runtime/RuntimeTypes.lime` |
| Metadata / wire string constants | `idl/types/ai/MetadataKeys.lime`, `MetadataValues.lime`, `JsonKeys.lime` |
| LiteRT wire roles & extra_context (C++ internal) | `src/ai/litertlm/LiteRtLmWire.h` |
| C++ implementation | `src/core/<module>/<ClassName>Impl.cpp`, `src/memory/<name>/<ClassName>Impl.cpp`, `src/ai/runtime/**/*.cpp`, or `src/ai/<name>/<ClassName>.cpp` |
| Module CMake build file | `src/core/CMakeLists.txt`, `src/memory/<name>/CMakeLists.txt`, `src/ai/runtime/CMakeLists.txt`, `src/ai/<name>/CMakeLists.txt` |
| C++ unit tests | `test/<domain>/<name>/<module>.cpp` |
| Standalone CLI source | `platforms/standalone/src/` |
| Android library module | `platforms/android/EdgeKernel<ModuleName>/` |
| iOS xcframework output | `platforms/ios/XCFrameworks/` (gitignored; built by `make platform i` or `make ios`) |
| Python tooling | `requirements.txt` + `.venv/` (gitignored) |
| CMake helper modules | `cmake/` |

Generated C++ headers, Kotlin sources, and Swift modules produced by Gluecodium live under the CMake build directory only — never in the repository.

---

## 6. File Naming

- C++ implementation files: **`PascalCase.cpp`** matching the class name (e.g. `MemoryImpl.cpp`, `LiteRtLmChatCompletion.cpp`)
- LimeIDL files: **`PascalCase.lime`** matching the Lime class name (e.g. `Memory.lime`)
- CMake files: **`CMakeLists.txt`** (standard) or **`snake_case.cmake`** for helper modules (e.g. `tools.cmake`)
- Kotlin generated bindings: **`PascalCase.kt`** (Gluecodium output; do not hand-edit generated files)
- Swift files: **`PascalCase.swift`** (samples and generated; match Swift conventions)

---

## 7. iOS Layer (`platforms/ios/`, `samples/ios/`)

- All Kotlin/Swift bindings are **generated by Gluecodium** — do not write hand-coded Swift wrappers around the generated classes.
- Handwritten **orchestration** in SPM `Sources/` or Android `src/main/kotlin/` is allowed for connector factories and native loaders (e.g. `LiteRtLmConnectorFactory`, `MemoryConnectorFactory`, `NativeLibraryLoader`). Do not reimplement or fork Gluecodium types beyond that layer.
- **SPM product vs Swift `import` (canonical):**
  - **Link** in Xcode / `Package.swift`: always the `Kit` library products (`EdgeKernelCoreKit`, `EdgeKernelMemoryKit`, `EdgeKernelAIKit`). The suffix avoids SPM product names shadowing xcframework Swift module names.
  - **`import EdgeKernelCore`:** Gluecodium Core types after linking `EdgeKernelCoreKit`. Core’s Kit target is binary-only — there is no `import EdgeKernelCoreKit` module.
  - **`import EdgeKernelMemory` / `import EdgeKernelAI`:** Gluecodium connector types (e.g. direct `LiteRtLmChatCompletion(...)` in harness code). Requires the matching `Kit` product linked.
  - **`import EdgeKernelMemoryKit` / `import EdgeKernelAIKit`:** `MemoryConnectorFactory` / `LiteRtLmConnectorFactory`. Kit targets re-export the xcframework modules via `@_exported import`.
  - **`EdgeKernel`:** SPM product and Swift module are both `EdgeKernel` (pure Swift; no `Kit`).
- When adding a new native library for iOS: add `add_library` + `gluecodium_generate` (MAIN_ONLY) with `OUTPUT_NAME EdgeKernel<Name>` in root `CMakeLists.txt`; extend `build_xcframeworks` in `platforms/ios/CMakeLists.txt`; add `platforms/ios/EdgeKernel<Name>/Package.swift` with a `.binaryTarget` and a `.library` product (with `Kit` suffix). The Swift module name is the framework `OUTPUT_NAME`. Optional: add a source `Kit` target for factories/loaders that `@_exported import` the xcframework module.
- `platforms/ios/XCFrameworks/` is gitignored. CI or release pipelines must run `make platform i` (or `make ios`) before publishing the Swift package.

---

## 8. Android Layer (`platforms/android/`, `samples/android/`)

- Each native library corresponds to one Gradle module under `platforms/android/` (e.g. `EdgeKernelCore`, `EdgeKernelMemory`, `EdgeKernelAI`). Optional modules expose `MemoryConnectorFactory` / `LiteRtLmConnectorFactory` for native load + client creation; apps must not call `System.loadLibrary` directly.
- Kotlin package root: **`io.github.bgaurav7`** (`GLUECODIUM_KOTLIN_PACKAGE` on all targets). The Lime package path (e.g. `edgekernel.memory.inmemory`) adds further sub-package nesting. Lime `package` lines must **not** include `io.github.bgaurav7` when `GLUECODIUM_KOTLIN_PACKAGE` is set; use paths like `edgekernel.core` only.
- JNI `.so` names: `libEdgeKernelCore.so`, `libEdgeKernelMemory.so`, `libEdgeKernelAI.so`.
- **C++ STL on Android:** Gradle passes `-DANDROID_STL=c++_static` into CMake for all three library modules. Release AARs therefore do **not** contain `libc++_shared.so` from EdgeKernel’s own build; the runtime is linked into each `libEdgeKernel*.so`. LiteRT **prebuilt** `.so` files shipped in `EdgeKernelAI` were checked with `llvm-readobj --needed-libs` (pinned LiteRT-LM 0.11.0): they list only `libc` / `libm` / `libdl` / `liblog` (plus EGL/GLES where applicable), not `libc++_shared.so`.
- All `.so` targets set `-z,max-page-size=16384` (Android 15+/16 requirement). Do not remove.
- LiteRT-LM Android Bazel builds require `ANDROID_NDK_HOME` pointing to a valid NDK root (r28b+ expected by current integration checks).
- The sample app resolves **Maven Local AARs** (`mavenLocal()` in `samples/android/settings.gradle.kts`). Run `make platform a` (or `./gradlew publishToMavenLocal` in `platforms/android`) before building the sample.
- `edgeKernelVersion` in both `platforms/android/gradle.properties` and `samples/android/gradle.properties` must be kept in sync with `project(VERSION ...)` in root `CMakeLists.txt`. Use `make set-version` to update all four locations atomically.

---

## 9. Tests (`test/`)

- Framework: **doctest** 2.5.2.
- Test names: describe **behavior**, not ticket numbers (e.g. `"EdgeKernel hello world"`, `"EdgeKernelMemory greet"`).
- Link order mirrors production: `EdgeKernelCore` → `EdgeKernelMemory` / `EdgeKernelAiRuntime` → `EdgeKernelAI`. Use per-module test binaries (`EdgeKernelAiTests` does not link Memory; see `test/CMakeLists.txt`).
- Version test (`test/memory/inmemory/memory.cpp`): verifies `EDGEKERNELMEMORY_VERSION` matches the version parsed from root `CMakeLists.txt` at configure time. If you bump the version with `make set-version`, re-run tests.
- Run locally:
  ```bash
  cmake -S test -B build/test
  cmake --build build/test
  ctest --test-dir build/test --output-on-failure
  ```
- Coverage: configure with `-DENABLE_TEST_COVERAGE=ON`; flags `-O0 -g -fprofile-arcs -ftest-coverage` are applied automatically.

---

## 10. Versioning

The authoritative version is `project(VERSION x.y.z)` in root `CMakeLists.txt`. It is mirrored in three additional locations:

1. `platforms/android/gradle.properties` — `edgeKernelVersion`
2. `samples/android/gradle.properties` — `edgeKernelVersion`
3. `samples/ios/EdgeKernelBench.xcodeproj/project.pbxproj` — `MARKETING_VERSION` and `CURRENT_PROJECT_VERSION`

Always bump with:
```bash
make set-version VERSION=x.y.z
```

Never edit these four locations manually — the version test will catch any mismatch at configure time.

---

## 11. CI Expectations (`.github/workflows/ci.yml`)

Every push to `main`/`master` and every PR must pass:

1. Configure and build the `test` subproject with Ninja on Ubuntu.
2. Run CTest — all tests must pass.
3. `scripts/lint.sh build/test`: formatting, then `clang-tidy` on every translation unit of this build (LiteRT-LM off). Every `bugprone`, `clang-analyzer` and `performance` finding fails (see `.clang-tidy` for the few exclusions). Code compiled only with LiteRT-LM on is formatted but not analysed in CI (a known gap; closing it needs a LiteRT-LM build in CI). Run it locally with `make lint`, or `scripts/lint.sh <build dir>` on a build configured with `-DCMAKE_EXPORT_COMPILE_COMMANDS=ON`; without that flag the script stops with an error.

Changes that fail format, tidy, or tests must not merge.

---

## 12. Comments and Documentation

- **Public API** is documented in `.lime` files — describe behavior there. C++ implementation comments explain **non-obvious invariants or the why**, not what the code does.
- **TODOs:** `// TODO(username): description` — bare `// TODO: fix` is not acceptable.
- Do not add top-level documentation files unless asked. `README.md`, `CONVENTIONS.md`, and `AGENTS.md` are the three authoritative documents.

---

## 13. Contract strings (metadata & LiteRT wire JSON)

Cross-platform contract strings live in **Lime** (`idl/types/ai/`) and are generated into C++, Kotlin, and Swift. C++ LiteRT-LM code may also use **`LiteRtLmWire.h`** for wire roles and Jinja `extra_context` keys that are not part of the public SDK surface.

### Which constant to use

| Struct | When to use | Example |
|---|---|---|
| **`MetadataKeys`** | Keys on `ChatMessage.metadata`, `InferenceResult.metadata`, `StreamChunk.metadata`, `ModelInfo.attributes` | `MetadataKeys.ERROR` / `MetadataKeys.error` (Swift) → wire `"error"` |
| **`MetadataValues`** | Values stored under those keys | `MetadataValues.TIER_REQUESTED` → `"requested"`; `VALUE_TRUE` → `"true"` |
| **`JsonKeys`** | Building or parsing **LiteRT/OpenAI message JSON** (roles, content, tool_calls, multimodal parts) | `JsonKeys.TOOL_CALLS` → `"tool_calls"`; `TYPE_VALUE_FUNCTION` → `"function"` |
| **`LiteRtLmWire.h`** | C++ only: wire role strings, `extra_context` tool-choice keys, accelerator wire names | `kWireRoleModel`, `kExtraToolChoiceRequired` |

Do **not** confuse **`MetadataKeys.TOOL_CALLS`** (`"toolCalls"`, metadata/history) with **`JsonKeys.TOOL_CALLS`** (`"tool_calls"`, model JSON). UI line tags like `"thinking"` / `"error"` in sample screens are display labels, not metadata keys.

### Adding or changing a contract string

1. Edit the appropriate `.lime` struct (`MetadataKeys`, `MetadataValues`, or `JsonKeys`).
2. Reconfigure/rebuild so Gluecodium regenerates bindings (`cmake` for C++ tests; `make platform a` / `make platform i` for mobile samples).
3. Replace literals in `src/`, `platforms/`, and `samples/` that participate in the contract. C++ tests may keep full wire JSON fixtures; prefer `JsonKeys` + `LiteRtLmWire` in assertions for maintainability.

Lime identifiers are `SCREAMING_SNAKE`; generated Kotlin/Swift use camelCase members (`MetadataKeys.toolCalls`, `JsonKeys.typeValueFunction`).

### Intentional exceptions (no IDL constant required)

- Bench harness report keys (scores, perf metrics) — local to eval flows.
- EdgeMMEval control tokens (`__SKIP_*`, `__TIMEOUT__`, …).
- Demo Info screens (`connector_name`, `model_family`, …) — display-only, not `ModelInfo.attributes`.
- Arbitrary keys inside tool **argument** JSON blobs (model-defined schema).

---

## 14. Public runtime API tiers

Progressive disclosure is enforced in Lime, not in sample apps:

| Tier | Lime / factory entry | Who owns the session |
|------|----------------------|----------------------|
| **1 — Simple** | `LiteRtLm.makeChatCompletion(modelPath, settings)` | Runtime (via connector-internal session) |
| **2 — Advanced** | `InferenceRuntime.createSession` + `LiteRtLm.makeChatCompletion(session, settings)` | Caller (`session.close()` required) |
| **3 — Observability** | `InferenceRuntime.diagnostics` → snapshots, metrics, event ring buffer | N/A (read-only) |

Internal runtime implementation (`SessionCoordinator`, `ModelOrchestrator`, `GpuHealthState`, …) lives under `src/ai/runtime/` and is **not** exported in Lime. Backend selection and CPU fallback (`allowFallback`, `GpuHealthState`) are native concerns — do not hardcode emulator or chipset guards in samples.

Gluecodium Kotlin `SessionOptions` uses a no-arg constructor; set fields after construction or use helpers in the `edge-kernel` SDK (`sessionOptions()`, `SessionOptionsDefaults`).

---

## 15. What Not To Do

- Do not add `using namespace` in headers.
- Do not commit build artifacts, generated Gluecodium output, or `compile_commands.json`.
- Do not change Gluecodium Kotlin package names or Swift module names casually — consumers (Gradle, SPM, Xcode) depend on these and changes break all downstream imports simultaneously.
- Do not "fix" `snake_case` generated method names to `PascalCase` in only one layer — the name is set by Gluecodium and must be consistent across all language bindings.
- Do not use in-source builds.
- Do not use string literals for metadata keys, metadata values, or LiteRT message JSON field names when a `MetadataKeys` / `MetadataValues` / `JsonKeys` constant exists.
- Do not store LiteRT wire keys (`tool_calls`, snake_case JSON) in `ChatMessage.metadata` — use camelCase `MetadataKeys` there and `JsonKeys` only when serializing model messages.

---

## References

- [Google C++ Style Guide](https://google.github.io/styleguide/cppguide.html)
- [Gluecodium](https://github.com/heremaps/gluecodium)
- `AGENTS.md` — build commands, repository map, safe/risky files, agent rules
- `README.md` — architecture, platform layout, prerequisites, build quick-start
