# EdgeKernel

An on-device agent kernel for LiteRT-LM. Not affiliated with Google.

A cross-platform, on-device Agent SDK built on [LiteRT](https://ai.google.dev/edge/litert), designed with the philosophy of [Semantic Kernel](https://github.com/microsoft/semantic-kernel). EdgeKernel runs LLM-powered agents entirely on-device, exposing native interfaces to Android (Kotlin) and iOS/macOS (Swift) through [Gluecodium](https://github.com/heremaps/gluecodium)-generated bindings, and ships as a standalone C++ library for desktop and embedded targets. The core is written once in C++; LimeIDL is the API contract; no manual glue code exists between languages.

---

## Repository Structure

```
edge-kernel-core/
├── idl/                       # LimeIDL — versioned public API contract
│   ├── core/Kernel.lime
│   ├── memory/inmemory/Memory.lime
│   ├── runtime/               # InferenceRuntime, InferenceSession, RuntimeDiagnostics
│   ├── ai/                    # Connectors, ToolCalling, AiSettings, …
│   └── ai/litertlm/LiteRtLm.lime
├── src/                       # Hand-written C++ implementations
│   ├── core/kernel/
│   ├── memory/inmemory/       # EdgeKernelMemory
│   ├── ai/runtime/            # EdgeKernelAiRuntime (merged into Core on mobile)
│   └── ai/litertlm/           # EdgeKernelAI
├── platforms/
│   ├── android/               # Gradle multi-module → .aar per library
│   ├── ios/                   # CMake builds xcframeworks; EdgeKernel*/Package.swift SPM wrappers
│   └── standalone/            # CMake CLI: src/main.cpp (cxxopts)
├── test/                      # doctest suite — CMake subproject
├── samples/
│   ├── android/               # Kotlin demo app (Maven Local AARs from make platform a)
│   └── ios/                   # SwiftUI demo app
├── cmake/                     # CPM.cmake, tools.cmake (sanitizers/ccache), plist template
├── docs/                      # Doxygen + m.css docs
├── external/                  # Reference only — not built
├── scripts/set-version.py     # Bumps semver in all four locations
├── scripts/run-sample-android.sh
├── scripts/run-sample-ios.sh  # Used by make dev i
├── CMakeLists.txt             # Root: all three C++ library targets + CPM deps
├── Makefile                   # dev, platform, format (short a/i/c/f goals), test, docs, …
└── requirements.txt           # Python tooling (clang-format, cmake-format, jinja2)
```

Generated C++ headers, Kotlin sources, and Swift modules (Gluecodium output) live only in the CMake build directory — there is no checked-in `generated/` tree.

---

## Platform Support

| Platform | Language Bridge | Build System | Min OS / SDK |
|---|---|---|---|
| Android | C++ core + Gluecodium JNI + Kotlin | Gradle 8.12.1 + CMake | minSdk 24 |
| iOS / macOS | C++ core + Gluecodium Swift modules + xcframeworks | CMake (Xcode generator) + SPM | iOS 26.2 |
| Standalone | C++ only | CMake | macOS / Linux / Windows (C++17 toolchain) |

The Swift package requires iOS 26.2 for every product. `EdgeKernelAIKit` loads Google's prebuilt
`GemmaModelConstraintProvider` library, which is built for 26.2, and Swift packages set one minimum
OS for all products.

---

## Prerequisites

### All platforms
- CMake ≥ 3.14
- JDK (any modern version; `JAVA_HOME` must be set) — Gluecodium is a JVM tool
- Python 3 + virtualenv — for format tooling and docs (`make install-deps` handles this)
- Bazel toolchain on `PATH` (**Bazelisk preferred**) — LiteRT-LM is built via Bazel
  and iOS xcframework packaging invokes `bazel` directly, so ensure a `bazel`
  command exists (native Bazel install or Bazelisk shim/symlink)
- `rustc` on `PATH` — required when `EDGEKERNEL_WITH_LITERTLM=ON` (default)
- `curl` or `wget` + `unzip` — required by `scripts/setup-deps.sh` / `scripts/download-model.sh`
- Doxygen (for `make docs`) must be installed and available on `PATH` (macOS/Homebrew example: `brew install doxygen`)
- `make lint` uses the clang-format and clang-tidy versions pinned in `requirements.txt` (`make install-deps` installs them into `.venv/`); `make tidy` uses whatever clang-tidy is on `PATH`

### Android
- Android SDK with NDK
- Gradle (wrapper provided at `platforms/android/gradle/wrapper/`)
- `ANDROID_NDK_HOME` set to an NDK root (LiteRT-LM Bazel bridge validates this)

### iOS
- macOS with Xcode installed
- Xcode command-line tools

### Gluecodium (required before first build)

CMake runs Gluecodium from Maven Local. Publish it once after CPM first downloads it:

```bash
cd "$(find "${CPM_SOURCE_CACHE:-$HOME/.cache/CPM}/gluecodium" -mindepth 2 -maxdepth 2 -type d | head -1)"
./gradlew publishToMavenLocal
```

### LiteRT-LM dependencies (required for LiteRT-enabled targets)

```bash
make setup-deps ai litertlm
make download-model
```

This downloads pinned LiteRT-LM and LiteRT C SDK artifacts into `third_party/`
and pulls model files into `third_party/models/`.

---

## Building

### Core library + tests

```bash
cmake -S test -B build/test
cmake --build build/test
ctest --test-dir build/test --output-on-failure
```

### Standalone CLI

From the repo root:

```bash
make dev
# optional: make dev DEV_ARGS='--help'
```

Or configure/build manually:

```bash
cmake -S platforms/standalone -B build/standalone
cmake --build build/standalone
./build/standalone/EdgeKernel --help
```

### iOS (xcframeworks)

```bash
make platform i
# or: make ios   (forwards to platform i)
```

Or with CMake directly:

```bash
cmake -S platforms/ios -B build/ios
cmake --build build/ios --target build_xcframeworks
```

Produces `platforms/ios/XCFrameworks/*.xcframework` (simulator arm64 + device arm64 slices per library).

Swift Package Manager exposes each xcframework as its own local package:
`platforms/ios/EdgeKernelCore`, `EdgeKernelMemory`, and `EdgeKernelAI`
(products: `EdgeKernelCoreKit`, `EdgeKernelMemoryKit`, `EdgeKernelAIKit`). Link those `Kit` products in Xcode; see [SPM Kit suffix](#key-concepts) for which `import` to use in Swift.

### Android (AAR → Maven Local)

`make platform a` builds release AARs and publishes them to the local Maven
repository (`~/.m2/repository`) so downstream projects (e.g. `edge-kernel`) can
resolve them via `mavenLocal()`:

```bash
make platform a
# or: make android   (forwards to platform a)
```

Or from Gradle directly:

```bash
cd platforms/android && ./gradlew publishToMavenLocal
```

Published coordinates (version from `platforms/android/gradle.properties`,
`edgeKernelVersion`):

- `io.github.bgaurav7.edgekernel:edge-kernel-core`
- `io.github.bgaurav7.edgekernel:edge-kernel-memory`
- `io.github.bgaurav7.edgekernel:edge-kernel-ai`

To build AAR files under `build/outputs/aar/` without publishing:

```bash
cd platforms/android && ./gradlew assembleRelease
```

Build **both** mobile stacks: `make platform` (xcframeworks + Maven Local AARs).

Published Android JNI libraries are linked with **`c++_static`** (LLVM libc++ inside each `libEdgeKernel*.so`), so they do **not** ship `libc++_shared.so`. Use an NDK compatible with the version pinned in `platforms/android/gradle/libs.versions.toml` (`ndk = …`) when rebuilding or integrating other native code.

### Format checks

```bash
make install-deps   # create .venv/ and install Python tooling (one-time)
make format         # check then fix (clang-format + cmake-format via CMake)
make format c       # check only (no writes)
make format f       # apply fixes
make lint           # the CI gate: clang-format then clang-tidy with the pinned tools (see requirements.txt)
make tidy           # run clang-tidy via CMake static analyzer integration (not the CI gate)
```

(`make check-format` and `make fix-format` invoke the same CMake targets as `make format c` and `make format f`.)

---

## Running the Samples

### Standalone CLI

```bash
make dev
# optional: make dev DEV_ARGS='--name World --lang en'
```

### iOS Sample (device or Simulator, CLI)

1. Publish Gluecodium to Maven Local (see Prerequisites) and ensure Xcode is installed.
2. From repo root:
   ```bash
   make dev i
   # or with a different model:
   make dev i m=gemma-3n-e2b
   ```
   This runs `make platform i`, builds the sample with `xcodebuild`, then installs on a **connected iPhone/iPad** if `xcodebuild -showdestinations` lists one **and** a development team is available (`DEVELOPMENT_TEAM` / `IOS_DEVELOPMENT_TEAM`, or Team set in Xcode and saved into the project); otherwise it uses the **Simulator**. It launches the app and streams **logs in the same terminal** (stop with Ctrl+C). Use `IOS_USE_SIMULATOR=1` to force the Simulator, or `IOS_DEVICE_UDID=…` to pick a specific device.

3. Alternatively, open `samples/ios/EdgeKernelBench.xcodeproj` in Xcode, build and run (xcframeworks must exist under `platforms/ios/XCFrameworks/`).

### Android Sample (emulator/device, CLI)

1. Publish Gluecodium to Maven Local (see Prerequisites). Set `ANDROID_HOME` (or `ANDROID_SDK_ROOT`).
2. From repo root:
   ```bash
   make dev a
   # or with a different model:
   make dev a m=gemma-3n-e2b
   ```
   This runs `make platform a`, builds the debug APK and installs it with **`adb install`** on the chosen device (`ANDROID_SERIAL`), starts an emulator if none is connected, launches the app, then streams **foreground `adb logcat` in the same terminal** (stop with Ctrl+C).

3. Alternatively, use Android Studio or `cd samples/android && ./gradlew :app:assembleDebug` and install manually. Publish core AARs to Maven Local first (`make platform a`); the sample resolves them via `mavenLocal()` like `edge-kernel`.

### Working with Models

The `m=<model-id>` short form selects which model is downloaded and pushed to the device. Supported IDs:

| ID | Description | Modalities | Size |
|---|---|---|---|
| `gemma-4-e2b` | Gemma 4 E2B IT (default) | text + vision + audio | ~2.6 GB |
| `gemma-3n-e2b` | Gemma 3n E2B IT | text + vision + audio | ~2.5 GB |
| `gemma-3n-e4b` | Gemma 3n E4B IT | text + vision + audio | ~4.0 GB |
| `gemma-3-1b` | Gemma 3 1B IT | text only | ~850 MB |

```bash
# Download a model without running the sample
make download-model gemma-3n-e2b

# List all available model IDs
make download-model

# Push a model to the running device/simulator and relaunch the app
make dev a m=gemma-3n-e2b
make dev i m=gemma-3-1b
```

**Dynamic model discovery** — all sample screens (Chat, Vision, Audio, Structured Output, and every test configuration screen) scan the device's model directory at startup and populate a **Model** dropdown automatically. Any model pushed via `make dev a m=...` / `make dev i m=...` appears in the dropdown on the next screen open — no rebuild required. The app falls back to `gemma-4-E2B-it.litertlm` when no models are found.

---

## Architecture Overview

**The core is a C++ library.** All business logic — agent runtime, skill dispatch, model provider abstractions, and the LiteRT inference pipeline — lives in C++. The core is platform-agnostic: no JNI, no Objective-C, no platform SDK calls.

**LimeIDL is the API contract.** Every class, method, enum, and return type consumed by callers is declared in `.lime` files under `idl/`. Gluecodium reads these and generates C++ abstract base classes, Kotlin+JNI code for Android, and Swift modules for iOS. Hand-written C++ `*Impl` classes inherit the generated abstracts. Changing the public API always starts in Lime — editing only a `.cpp` will not propagate to Kotlin or Swift.

**Platform layers are packaging only.** `platforms/android/` and `platforms/ios/` contain build configuration that wraps the C++ shared libraries as AARs and xcframeworks respectively. All bridging code is generated. Samples under `samples/` consume the libraries via normal Kotlin and Swift idioms.

**LiteRT-LM builds through Bazel.** CMake integrates LiteRT-LM by invoking Bazel
(Bazelisk/bazel) and importing the produced link surface. On iOS packaging flows,
`platforms/ios/CMakeLists.txt` currently invokes `bazel build` directly for
LiteRT-LM prebuild targets.

**Runtime is a separate native module, merged into Core on mobile.** `EdgeKernelAiRuntime`
implements sessions, scheduling, governance, and model orchestration. `RuntimeFacade.cpp`
bridges Gluecodium `InferenceRuntime` into Core. On Android/iOS the runtime compiles as
an OBJECT library linked only into `EdgeKernelCore` (avoids a CMake link cycle). LiteRT-LM
(`EdgeKernelAI`) is the default backend adapter.

**Tiered connector access** (see `idl/ai/litertlm/LiteRtLm.lime`):

- **Tier 1** — `LiteRtLm.makeChatCompletion(modelPath, settings)`; session lifecycle is internal.
- **Tier 2** — `EdgeKernelRuntime.getRuntime().createSession(...)` then `LiteRtLm.makeChatCompletion(session, settings)`; caller owns `close()`.

**Cancel and blocking calls.** `InferenceSession.cancel()` and `cancelAgentScope` stop running and queued
requests and leave sessions open. Blocking calls are scheduled with admission control but run on the caller's
thread; they obey cancel and shutdown and report `CANCELLED`. A job that throws is reported as failed and does
not end the process. See the SDK's `docs/runtime.md` for limits.

The sibling [`edge-kernel`](../edge-kernel) repo provides agents, plugins, and SDK ergonomics on top of these factories.

---

## Key Concepts

- **Factory pattern** — Lime classes expose `static make(...)` or static factories (`LiteRtLm.makeChatCompletion`). Gluecodium requires `shared_ptr` for cross-language lifetime on connector types.
- **Module dependency chain** — `EdgeKernelCore` (COMMON runtime + mobile-absorbed `EdgeKernelAiRuntime`) → `EdgeKernelMemory` / `EdgeKernelAI`. Desktop: LiteRtLm also links AiRuntime PRIVATE. Build and link in this order.
- **Private implementation in anonymous namespace** — each `*Impl.cpp` defines its class in `namespace { ... }`, invisible to consumers. The `make()` factory in the real namespace is the only public entry point.
- **`snake_case` methods** — Gluecodium generates `snake_case` method names in C++ (`greet`). All hand-written overrides follow this convention. Do not "fix" to `PascalCase`.
- **SPM Kit suffix** — Link `EdgeKernelCoreKit`, `EdgeKernelMemoryKit`, and `EdgeKernelAIKit` in Xcode (not the bare xcframework names). In Swift: `import EdgeKernelCore` for Core types; `import EdgeKernelMemoryKit` / `import EdgeKernelAIKit` for connector factories; `import EdgeKernelMemory` / `import EdgeKernelAI` for Gluecodium types only when not using factories. `EdgeKernel` has no `Kit` suffix. Full rules: `CONVENTIONS.md` §7.

---

## Current API Surface vs Roadmap

**In `idl/` today:**

- **Memory** — in-memory `Memory`.
- **Runtime (Tier 2/3)** — `InferenceRuntime`, `InferenceSession`, `SessionOptions`, `ExecutionPriority`, `RuntimeDiagnostics` (`idl/runtime/`).
- **AI connectors** — `ChatCompletionConnector`, `TextGenerationConnector`, `EmbeddingGenerationConnector` (streaming, tools, constrained decoding, `submitToolResult`).
- **LiteRT-LM** — `LiteRtLm.makeChatCompletion` / `makeTextGeneration` / `makeEmbedding` (Tier 1 by `modelPath`, Tier 2 by `InferenceSession`), configured via `AiSettings`.

**What the runtime does not do:** LiteRT-LM is the only backend. The scheduler runs one queued job at a time in strict priority order, with no fairness or cooperative decoding; blocking calls run beside it. There is no persistence.

**Roadmap (not in this tree):** released packages, further backends, persistence, shared prefix caching.

---

## Versioning

Semantic version lives in `project(VERSION x.y.z)` in root `CMakeLists.txt`. It is mirrored in three other places. Always bump with:

```bash
make set-version VERSION=x.y.z
```

Releases (Maven Central AARs, a Swift package on GitHub releases): see [docs/RELEASING.md](docs/RELEASING.md).

---

## Additional Tools

Enabled at CMake configure time via flags in `cmake/tools.cmake`:

| Tool | Flag |
|---|---|
| Sanitizers | `-DUSE_SANITIZER=<Address\|Memory\|Undefined\|Thread\|Leak>` |
| Static analyzers | `-DUSE_STATIC_ANALYZER=<clang-tidy\|iwyu\|cppcheck>` |
| ccache | `-DUSE_CCACHE=ON` |
| Test coverage | `-DENABLE_TEST_COVERAGE=ON` |

---

## Documentation

```bash
make docs
open build/doc/doxygen/html/index.html
```

Requires `doxygen` on `PATH` (e.g. `brew install doxygen`). Python dependencies are installed by `make install-deps`.

---

## Thanks

Special thanks to [Semantic Kernel](https://github.com/microsoft/semantic-kernel)
for the philosophy that influenced EdgeKernel's design direction.

Also thanks to the projects this repository builds on directly:
- [LiteRT-LM](https://github.com/google-ai-edge/LiteRT-LM)
- [ModernCppStarter](https://github.com/TheLartians/ModernCppStarter)
- [Gluecodium](https://github.com/heremaps/gluecodium)

---

## Where to Go Next

- Engineering rules → `CONVENTIONS.md`
- Agent/AI assistant guide → `AGENTS.md`

---

## License

Licensed under the [Apache License 2.0](LICENSE).

## Maintainer

Gaurav Bansal ([@bgaurav7](https://github.com/bgaurav7))
