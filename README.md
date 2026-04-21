# CortexKernel

A cross-platform, on-device Agent SDK built on [LiteRT](https://ai.google.dev/edge/litert), designed with the philosophy of [Semantic Kernel](https://github.com/microsoft/semantic-kernel). CortexKernel runs LLM-powered agents entirely on-device, exposing native interfaces to Android (Kotlin) and iOS/macOS (Swift) through [Gluecodium](https://github.com/heremaps/gluecodium)-generated bindings, and ships as a standalone C++ library for desktop and embedded targets. The core is written once in C++; LimeIDL is the API contract; no manual glue code exists between languages.

---

## Repository Structure

```
cortexkernel/
├── idl/                       # LimeIDL — versioned public API contract
│   ├── kernel/Kernel.lime
│   ├── greeter/Greeter.lime
│   └── connectors/litert/LiteRT.lime
├── source/                    # Hand-written C++ implementations
│   ├── kernel/
│   ├── greeter/
│   └── connectors/litert/
├── platform/
│   ├── android/               # Gradle multi-module → .aar per library
│   ├── ios/                   # CMake builds xcframeworks; Package.swift is the SPM wrapper
│   └── standalone/            # CMake CLI executable (cxxopts)
├── test/                      # doctest suite — CMake subproject
├── samples/
│   ├── android/               # Kotlin demo app (composite Gradle build)
│   └── ios/                   # SwiftUI demo app
├── cmake/                     # CPM.cmake, tools.cmake (sanitizers/ccache), plist template
├── all/                       # Meta-project: standalone + tests + docs in one configure
├── documentation/             # Doxygen + m.css docs
├── external/                  # Reference only — not built
├── scripts/set-version.py     # Bumps semver in all four locations
├── CMakeLists.txt             # Root: all three C++ library targets + CPM deps
├── Makefile                   # Convenience wrappers for all build targets
└── requirements.txt           # Python tooling (clang-format, cmake-format, jinja2)
```

Generated C++ headers, Kotlin sources, and Swift modules (Gluecodium output) live only in the CMake build directory — there is no checked-in `generated/` tree.

---

## Platform Support

| Platform | Language Bridge | Build System | Min OS / SDK |
|---|---|---|---|
| Android | C++ core + Gluecodium JNI + Kotlin | Gradle 8.13 + CMake | [TO BE DETERMINED — not explicit in explored build.gradle.kts] |
| iOS / macOS | C++ core + Gluecodium Swift modules + xcframeworks | CMake (Xcode generator) + SPM | iOS 15 |
| Standalone | C++ only | CMake | macOS / Linux / Windows (C++17 toolchain) |

---

## Prerequisites

### All platforms
- CMake ≥ 3.14
- JDK (any modern version; `JAVA_HOME` must be set) — Gluecodium is a JVM tool
- Python 3 + virtualenv — for format tooling and docs (`make install-deps` handles this)

### Android
- Android SDK with NDK
- Gradle (wrapper provided at `platform/android/gradle/wrapper/`)

### iOS
- macOS with Xcode installed
- Xcode command-line tools

### Gluecodium (required before first build)

CMake runs Gluecodium from Maven Local. Publish it once after CPM first downloads it:

```bash
cd "$(find "${CPM_SOURCE_CACHE:-$HOME/.cache/CPM}/gluecodium" -mindepth 2 -maxdepth 2 -type d | head -1)"
./gradlew publishToMavenLocal
```

---

## Building

### Core library + tests

```bash
cmake -S test -B build/test
cmake --build build/test
ctest --test-dir build/test --output-on-failure
```

### Standalone CLI

```bash
cmake -S platform/standalone -B build/standalone
cmake --build build/standalone
./build/standalone/CortexKernel --help
```

### iOS (xcframeworks)

```bash
cmake -S platform/ios -B build/ios
cmake --build build/ios --target build_xcframeworks
# or: make ios
```

Produces `platform/ios/XCFrameworks/*.xcframework` (simulator arm64 + device arm64 slices per library).

### Android (AAR)

```bash
cd platform/android && ./gradlew assembleRelease
# or: make android
```

AAR output: `platform/android/CortexKernel*/build/outputs/aar/`.

### All targets at once

```bash
cmake -S all -B build
cmake --build build
```

### Format checks

```bash
make install-deps   # create .venv/ and install Python tooling (one-time)
make check-format   # dry-run
make fix-format     # apply
```

---

## Running the Samples

### Standalone CLI

```bash
cmake -S platform/standalone -B build/standalone && cmake --build build/standalone
./build/standalone/CortexKernel --name World --lang en
./build/standalone/CortexKernel --help
```

### iOS Sample

1. Run `make ios` to build the xcframeworks.
2. Open `samples/ios/CortexKernel.xcodeproj` in Xcode.
3. The project references `platform/ios` as a local Swift Package — xcframeworks must exist in `platform/ios/XCFrameworks/` before building.
4. Build and run on a simulator or device.

### Android Sample

1. Publish Gluecodium to Maven Local (see Prerequisites).
2. From repo root:
   ```bash
   cd samples/android && ./gradlew :app:assembleDebug
   ```
   The sample uses a composite build (`includeBuild("../../platform/android")`) — no checked-in AAR required.
3. Install the APK or run via Android Studio.

---

## Architecture Overview

**The core is a C++ library.** All business logic — agent runtime, skill dispatch, model provider abstractions, and the LiteRT inference pipeline — lives in C++. The core is platform-agnostic: no JNI, no Objective-C, no platform SDK calls.

**LimeIDL is the API contract.** Every class, method, enum, and return type consumed by callers is declared in `.lime` files under `idl/`. Gluecodium reads these and generates C++ abstract base classes, Kotlin+JNI code for Android, and Swift modules for iOS. Hand-written C++ `*Impl` classes inherit the generated abstracts. Changing the public API always starts in Lime — editing only a `.cpp` will not propagate to Kotlin or Swift.

**Platform layers are packaging only.** `platform/android/` and `platform/ios/` contain build configuration that wraps the C++ shared libraries as AARs and xcframeworks respectively. All bridging code is generated. Samples under `samples/` consume the libraries via normal Kotlin and Swift idioms.

---

## Key Concepts

- **Factory pattern** — every Lime class exposes `static std::shared_ptr<T> make(...)`. Gluecodium requires this for cross-language object lifetime management. All three current modules follow it.
- **Module dependency chain** — `CortexKernel` owns the Gluecodium COMMON runtime. `CortexKernelGreeter` and `CortexKernelConnectorsLiteRT` are `MAIN_ONLY` and link `CortexKernel` privately. Build and link in this order.
- **Private implementation in anonymous namespace** — each `*Impl.cpp` defines its class in `namespace { ... }`, invisible to consumers. The `make()` factory in the real namespace is the only public entry point.
- **`snake_case` methods** — Gluecodium generates `snake_case` method names in C++ (`hello_world`, `greet`). All hand-written overrides follow this convention. Do not "fix" to `PascalCase`.
- **SPM Kit suffix** — Swift Package products are named `CortexKernelKit` etc. to avoid shadowing the xcframework Swift module names. In Swift source, use `import CortexKernel` (the module name), not the product name.

---

## Current API Surface vs Roadmap

**In `idl/` today:** `Kernel` (`helloWorld()`), `Greeter` (`greet(LanguageCode)`), `LiteRTConnector` (`helloWorld()`) — minimal stubs that validate the full Gluecodium multi-target pipeline end-to-end.

**Roadmap (not yet in this tree):** `AgentRuntime`, `SkillRegistry`, `ModelProvider`, and the full LiteRT inference pipeline. Architecture references to these should be read as directional until matching `.lime` files exist under `idl/`.

---

## Versioning

Semantic version lives in `project(VERSION x.y.z)` in root `CMakeLists.txt`. It is mirrored in three other places. Always bump with:

```bash
make set-version VERSION=x.y.z
```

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

## Where to Go Next

- Engineering rules → `CONVENTIONS.md`
- Agent/AI assistant guide → `AGENTS.md`
- LimeIDL syntax reference → `external/gluecodium-calculator/lime/Calculator.lime`
- Gluecodium upstream → https://github.com/heremaps/gluecodium
