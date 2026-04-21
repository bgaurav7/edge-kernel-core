# CortexKernel

A cross-platform, on-device Agent SDK built on [LiteRT](https://ai.google.dev/edge/litert), designed with the philosophy of [Semantic Kernel](https://github.com/microsoft/semantic-kernel).

---

## What it is

CortexKernel is a C++ SDK that runs LLM-powered agents entirely on-device. It exposes native interfaces to Android (Kotlin) and iOS/macOS (Swift) through [Gluecodium](https://github.com/heremaps/gluecodium)-generated bindings, and ships as a standalone C++ library for desktop and embedded targets.

The core is written once in C++. Platform bindings are generated from a single LimeIDL contract — no manual glue code, no drift between platforms.

---

## Architecture

**Target shape** (roadmap): agent runtime, skills, and model provider surfaces sit on a single C++ core, with LimeIDL as the contract and LiteRT below for on-device inference.

```
┌──────────────────────────────────────────────┐
│            CortexKernel C++ Core             │
│  (planned) AgentRuntime · SkillRegistry ·   │
│            ModelProvider                      │
└──────────────┬───────────────────────────────┘
               │  LimeIDL contract (.lime files)
       ┌───────┼────────┬───────────┐
       ▼       ▼        ▼           ▼
   Kotlin    Swift    Obj-C     Standalone
   (Android) (iOS/    (macOS)   C++ library
             macOS)
       │
       ▼
  LiteRT CompiledModel API
  CPU · GPU · NPU
```

See **Current API surface** below for what is implemented in this repository today.

---

## Platform targets

| Target | Output | Consumed via |
|---|---|---|
| Android | `.aar` | Gradle / Maven Local |
| iOS / macOS | `.xcframework` | Swift Package |
| Standalone C++ | `.so` / `.dylib` / `.a` | CMake `find_package` |

---

## Project structure

```
cortexkernel/
├── idl/                       # LimeIDL — versioned public API
│   ├── kernel/Kernel.lime
│   ├── greeter/Greeter.lime
│   └── connectors/litert/LiteRT.lime
├── source/                    # C++ implementations (Gluecodium calls into these)
│   ├── kernel/
│   ├── greeter/
│   └── connectors/litert/
├── include/                   # Public/generated C++ headers (install tree)
├── test/                      # doctest suite (CMake subproject)
├── platform/
│   ├── android/               # Gradle → AAR
│   ├── ios/                   # XCFramework + SwiftPM wrapper
│   └── standalone/            # CLI demo (cxxopts)
├── all/                       # Meta-project: standalone + tests + docs
├── cmake/                     # CPM, presets, plist templates, tools
├── CMakeLists.txt
└── CMakePresets.json
```

Gluecodium output (Kotlin, Swift, generated C++ headers) lives under the **build directory** for a given configure — there is no checked-in `generated/` tree at the repository root.

---

## Current API surface vs roadmap

**In `idl/` today:** `Kernel`, `Greeter` (with `LanguageCode`), and `LiteRTConnector` — minimal hello-world surfaces used to validate the multi-target Gluecodium pipeline.

**Roadmap (not yet in this tree):** broader agent-runtime modules (e.g. agent runtime, skill registry, model provider) and additional `.lime` files as the SDK grows. Documentation elsewhere in this README that describes streaming, full agent pipelines, or extra modules should be read as **directional** until matching files exist under `idl/`.

---

## Key design decisions

**LimeIDL is the contract.** All public API is defined in `.lime` files under `idl/`. C++ implementation details are invisible to consumers. Adding a private method or refactoring internals never touches the generated bindings.

**Streaming (planned).** For streaming agent output, the intended approach is Gluecodium `interface` types so Kotlin/Swift get native async patterns; this repo does not yet expose those interfaces in `idl/`.

**Versioning is explicit.** `@Deprecated` and `@Skip` annotations in LimeIDL propagate to every platform's generated code simultaneously. Breaking changes require an intentional IDL change — nothing leaks through by accident.

---

## Supported models

Any `.tflite` model compatible with LiteRT — including Gemma, Phi, and LLaMA variants quantised for edge deployment. LiteRT-LM is used for LLM-specific inference (tokenisation, KV-cache, streaming decode).

---

# Base Project

## Features

- [Modern CMake practices](https://pabloariasal.github.io/2018/02/19/its-time-to-do-cmake-right/)
- Suited for single header libraries and projects of any scale
- Clean separation of library and executable code
- Integrated test suite
- Continuous integration via [GitHub Actions](https://help.github.com/en/actions/)
- Code coverage via [codecov](https://codecov.io)
- Code formatting enforced by [clang-format](https://clang.llvm.org/docs/ClangFormat.html) and [cmake-format](https://github.com/cheshirekow/cmake_format) via [Format.cmake](https://github.com/TheLartians/Format.cmake)
- Reproducible dependency management via [CPM.cmake](https://github.com/TheLartians/CPM.cmake)
- Installable target with automatic versioning information and header generation via [PackageProject.cmake](https://github.com/TheLartians/PackageProject.cmake)
- Automatic [documentation](https://thelartians.github.io/ModernCppStarter) and deployment with [Doxygen](https://www.doxygen.nl) and [GitHub Pages](https://pages.github.com)
- Support for [sanitizer tools, and more](#additional-tools)

## Usage

### Quick commands ([`Makefile`](Makefile))

From the repo root, run **`make help`**. Typical targets: **`make test`**, **`make standalone`**, **`make all`**, **`make docs`**, **`make ios`**, **`make android`**. By default, `make android` runs Gradle `assembleRelease` for all included Android modules (override with `make android ANDROID_GRADLE_TASK=<task>`). To bump the library semver everywhere (CMake **`project(VERSION)`**, Android **`cortexKernelVersion`** in both **`gradle.properties`**, iOS sample **`MARKETING_VERSION`** / build number), run **`make set-version VERSION=1.2.3`**. On Windows without `make`, run the same **`cmake -S … -B …`** lines from the `Makefile` (or use WSL).

### Adjust the template to your needs

- Use this repo [as a template](https://help.github.com/en/github/creating-cloning-and-archiving-repositories/creating-a-repository-from-a-template).
- Replace all occurrences of the template library name in the relevant CMakeLists.txt with your project name (this repo uses **`CortexKernel`**).
  - Native targets **`CortexKernel`**, **`CortexKernelGreeter`**, **`CortexKernelConnectorsLiteRT`** each have a PackageProject install and **`find_package(<Name>)`** → **`CortexKernel::<Name>`**. `project(CortexKernel)` sets the overall include prefix (`include/cortexkernel-*`).
  - Remember to rename the `include/greeter` directory to use your project's lowercase name and update all relevant `#include`s accordingly.
- Replace the source files with your own
- For header-only libraries: see the comments in [CMakeLists.txt](CMakeLists.txt)
- Add [your project's codecov token](https://docs.codecov.io/docs/quick-start) to your project's github secrets under `CODECOV_TOKEN`
- Happy coding!

Eventually, you can remove any unused files, such as the standalone directory or irrelevant github workflows for your project.
Feel free to replace the License with one suited for your project.

To cleanly separate the library and subproject code, the outer `CMakeList.txt` only defines the library itself while the tests and other subprojects are self-contained in their own directories. 
During development it is usually convenient to [build all subprojects at once](#build-everything-at-once).

### Gluecodium (Lime / code generation)

The Lime API (e.g. class `Greeter`) is defined in [idl/greeter/Greeter.lime](idl/greeter/Greeter.lime) and generated by [Gluecodium](https://github.com/heremaps/gluecodium). **Install** (non-Xcode generators) emits three configs: **`CortexKernelConfig.cmake`**, **`CortexKernelGreeterConfig.cmake`**, **`CortexKernelConnectorsLiteRTConfig.cmake`**. Use **`find_package(CortexKernel)`** (and/or the other two; satellites depend on **`CortexKernel`**). Link **`CortexKernel::CortexKernel`**, **`CortexKernel::CortexKernelGreeter`**, **`CortexKernel::CortexKernelConnectorsLiteRT`**. CMake runs the generator via Gradle; the tool JAR is resolved from **Maven Local** as `com.here.gluecodium:gluecodium` (matching the version pinned in [CMakeLists.txt](CMakeLists.txt), currently `14.1.1`). **Publish once** after CPM has cloned Gluecodium (e.g. after the first `cmake -S . -B build`):

```bash
# Use the path printed by CPM under your cache, e.g.:
cd ~/.cache/CPM/gluecodium/*/ 2>/dev/null || cd "${CPM_SOURCE_CACHE:-$HOME/.cache/CPM}/gluecodium"/*/
./gradlew publishToMavenLocal
```

You need a **JDK** and, for some environments, **`JAVA_HOME`** so CMake can run the Gluecodium tool (JVM); Android bindings are generated as **Kotlin**, not Java sources.

### Build and run the standalone target

Use the following command to build and run the executable target.

```bash
cmake -S platform/standalone -B build/standalone
cmake --build build/standalone
./build/standalone/CortexKernel --help
```

### Build and run test suite

Use the following commands from the project's root directory to run the test suite.

```bash
cmake -S test -B build/test
cmake --build build/test
CTEST_OUTPUT_ON_FAILURE=1 cmake --build build/test --target test

# or simply call the executable: 
./build/test/CortexKernelTests
```

To collect code coverage information, run CMake with the `-DENABLE_TEST_COVERAGE=1` option.

### Run clang-format

Use the following commands from the project's root directory to check and fix C++ and CMake source style.
This requires _clang-format_, _cmake-format_ and _pyyaml_ to be installed on the current system.

```bash
cmake -S test -B build/test

# view changes
cmake --build build/test --target format

# apply changes
cmake --build build/test --target fix-format
```

See [Format.cmake](https://github.com/TheLartians/Format.cmake) for details.
Install the Python dependencies (format tools and, for docs, Jinja2 + Pygments) into a **project virtualenv** (`.venv/`) so installs work on **PEP 668**–managed Pythons (e.g. Homebrew):

```bash
make install-deps   # creates .venv/ if needed, then pip install -r requirements.txt
```

To install manually, create a venv and use its `pip` (do not use `pip install` onto the system Homebrew Python).

### Build the documentation

The documentation is automatically built and [published](https://thelartians.github.io/ModernCppStarter) whenever a [GitHub Release](https://help.github.com/en/github/administering-a-repository/managing-releases-in-a-repository) is created.
To manually build documentation, call the following command.

```bash
make docs           # runs install-deps, then configures with .venv/bin/python
# view the docs
open build/doc/doxygen/html/index.html
```

The [`Makefile`](Makefile) sets **`Python3_EXECUTABLE`** to **`.venv/bin/python`** so m.css uses the same environment as `pip install -r requirements.txt`. To create the venv with a specific interpreter, use `make install-deps PYTHON=/path/to/python3`. If you configure CMake yourself, point at that venv, e.g. **`-DPython3_EXECUTABLE="$PWD/.venv/bin/python"`**.

You also need the **Doxygen** binary on your `PATH` (e.g. `brew install doxygen`).

### Build everything at once

The project also includes an `all` directory that allows building all targets at the same time.
This is useful during development, as it exposes all subprojects to your IDE and avoids redundant builds of the library.

```bash
cmake -S all -B build
cmake --build build

# run tests
./build/test/CortexKernelTests
# format code
cmake --build build --target fix-format
# run standalone
./build/standalone/CortexKernel --help
# build docs
cmake --build build --target GenerateDocs
```

### Android library (`platform/android`)

From the repo root:

```bash
make android
```

Or from [platform/android](platform/android) with Gradle: `./gradlew assembleRelease`

The release **AAR** is under `platform/android/CortexKernelGreeter/build/outputs/aar/`. CMake for the native library is the **repository root** [CMakeLists.txt](CMakeLists.txt); the **`CortexKernelGreeter`** library module configures Gradle `externalNativeBuild` there. Ensure Gluecodium is published to Maven Local as above before building.

**Sample app ([`samples/android`](samples/android)):** the demo uses a [composite Gradle build](https://docs.gradle.org/current/userguide/composite_builds.html) (`includeBuild("../../platform/android")`) so the app depends on **`com.cortexswarm.cortexkernel:CortexKernelGreeter`** (resolved to the `:CortexKernelGreeter` project) instead of a checked-in or hardcoded AAR path. From the repo root, publish Gluecodium to Maven Local (see above), then:

```bash
cd samples/android && ./gradlew :app:assembleDebug
```

The Greeter module and sample app use **`cortexKernelVersion`** in [`platform/android/gradle.properties`](platform/android/gradle.properties) and [`samples/android/gradle.properties`](samples/android/gradle.properties) (keep them identical). CMake uses **`project(VERSION …)`** in the root [CMakeLists.txt](CMakeLists.txt). **`make set-version VERSION=x.y.z`** updates CMake, both Gradle files, and the iOS sample Xcode project in one step; there is no runtime “read VERSION file” step in builds.

### Apple / iOS — Swift package (`platform/ios`)

CortexKernel is a **library** meant to be consumed as a **Swift package**. CMake + Gluecodium build one **`.framework` per native library** (e.g. **`CortexKernelGreeter`**) the same way as upstream’s [calculator example](https://github.com/heremaps/gluecodium/tree/master/examples/calculator). A small **SwiftUI** demo lives under [`samples/ios`](samples/ios) and depends on the local package at [`platform/ios`](platform/ios).

1. Each iOS-eligible CMake target is built with the **Xcode** generator (needs **JDK** / **`JAVA_HOME`** and Gluecodium in Maven Local — see [Gluecodium (Lime / code generation)](#gluecodium-lime--code-generation)).
2. Run **`make ios`** (or directly `cmake -S platform/ios -B build/ios && cmake --build build/ios --target build_xcframeworks`) to produce **`platform/ios/XCFrameworks/<CortexKernel*>.xcframework`** (simulator + device slices per library). On disk the Mach-O framework uses a **`CortexKernel` prefix** (e.g. **`CortexKernelGreeter.framework`**) via **`OUTPUT_NAME`** in [CMakeLists.txt](CMakeLists.txt); the CMake target name is **`CortexKernelGreeter`** (import **`CortexKernel::CortexKernelGreeter`** after install).
3. **[`platform/ios/Package.swift`](platform/ios/Package.swift)** lists one **`.binaryTarget`** per xcframework. **SwiftPM library products** are named **`CortexKernelKit`**, **`CortexKernelGreeterKit`**, and **`CortexKernelLiteRTKit`** (a `Kit` suffix so they never match the framework **Swift module** names `CortexKernel`, `CortexKernelGreeter`, `CortexKernelConnectorsLiteRT` — if names matched, Xcode would emit an empty stub module that shadows the xcframework). In **Swift source**, **`import CortexKernel`** / **`import CortexKernelGreeter`** / **`import CortexKernelConnectorsLiteRT`** as usual (from the embedded frameworks). In Xcode’s package UI, link the **Kit** products; use all three when the app calls Greeter and LiteRT so the kernel is linked.

```bash
make ios
cd platform/ios
swift build   # or add this folder as an SPM dependency in Xcode
```

**Adding another native library for iOS:** add **`add_library` + `gluecodium_generate`** (and Lime) in the root [CMakeLists.txt](CMakeLists.txt) with the same Xcode/Swift pattern as **`CortexKernelGreeter`**, including **`OUTPUT_NAME CortexKernel<...>`** for the Xcode framework product; extend the `build_xcframeworks` target in **[`platform/ios/CMakeLists.txt`](platform/ios/CMakeLists.txt)** to build and package the new framework; append a **`.binaryTarget`** and a **`.library`** product whose **name does not equal** the framework’s Swift module name. Swift module names follow the framework **`OUTPUT_NAME`**.

The **`platform/ios/XCFrameworks/*.xcframework`** trees are **gitignored**; CI or release pipelines should run `make ios` (or the `build_xcframeworks` CMake target) before publishing the package. **`find_package` / PackageProject install rules** apply to **non-Xcode** generators only; Xcode builds produce Mach-O frameworks, which the bundled PackageProject helper does not install.

### Additional tools

The test and standalone subprojects include the [tools.cmake](cmake/tools.cmake) file which is used to import additional tools on-demand through CMake configuration arguments.
The following are currently supported.

#### Sanitizers

Sanitizers can be enabled by configuring CMake with `-DUSE_SANITIZER=<Address | Memory | MemoryWithOrigins | Undefined | Thread | Leak | 'Address;Undefined'>`.

#### Static Analyzers

Static Analyzers can be enabled by setting `-DUSE_STATIC_ANALYZER=<clang-tidy | iwyu | cppcheck>`, or a combination of those in quotation marks, separated by semicolons.
By default, analyzers will automatically find configuration files such as `.clang-format`.
Additional arguments can be passed to the analyzers by setting the `CLANG_TIDY_ARGS`, `IWYU_ARGS` or `CPPCHECK_ARGS` variables.

#### Ccache

Ccache can be enabled by configuring with `-DUSE_CCACHE=<ON | OFF>`.