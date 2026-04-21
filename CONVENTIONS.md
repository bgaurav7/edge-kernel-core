# CortexKernel — engineering conventions

This document defines how we write and build C++ in this repository. It aligns with the [Google C++ Style Guide](https://google.github.io/styleguide/cppguide.html) where that does not conflict with **Gluecodium**, **CMake**, or cross-language bindings.

---

## 1. Language and toolchain

- **C++ standard:** **C++17** (`CORTEX_KERNEL_CXX_STANDARD` in root `CMakeLists.txt`). Do not use C++20-only features unless the standard is bumped project-wide.
- **Build system:** **CMake** (minimum version in root `CMakeLists.txt`). **CPM** fetches dependencies; versions are pinned in CMake (e.g. Gluecodium, fmt, doctest, cxxopts).
- **No in-tree CMake builds:** Configure in a separate build directory (enforced in root `CMakeLists.txt`).
- **IDL:** Public API is declared in **`idl/**/*.lime`**. C++ implementations live under `source/**` and implement the generated abstract types. Changing behavior or signatures usually requires **Lime changes** plus regenerated bindings—not only edits to `*.cpp` files.

---

## 2. Gluecodium vs Google style (explicit exceptions)

Gluecodium generates C++ names and patterns. Treat these as **authoritative** unless we change Lime or generator options:

| Topic | Google default | This repo |
|--------|------------------|-----------|
| Function names | `PascalCase` | **`snake_case`** for generated and overriding methods (e.g. `hello_world`, `greet`, `make`) |
| Factory entry points | — | **`static make(...)`** returning **`std::shared_ptr`** for polymorphic Lime classes (cross-language lifetime). Do not switch to `std::unique_ptr` in hand-written code without an IDL and binding update. |
| Headers | Include guards; no `#pragma once` in hand-written headers | **Generated** headers use Gluecodium’s scheme; **no hand-written public `*.h` in-tree** next to `source/` today—includes are `<cortexkernel/...>` from the build/install tree. |
| File extension | `.cc` / `.hh` | **`.cpp`** for implementations (CMake and tooling assume this). |

When Google style and Gluecodium conflict, **follow Gluecodium for generated surface** and match existing hand-written code style in `source/`.

---

## 3. Hand-written C++ (`source/**/*.cpp`)

### Includes

- Every `*.cpp` should include **its generated API header first** (e.g. `#include <cortexkernel/greeter/Greeter.h>`), then a blank line, then:
  - C++ standard library headers (`<string>`, `<utility>`, …),
  - third-party headers (`<fmt/format.h>`, …),
  - other project includes if any.
- **Never** `using namespace std` or other namespaces at **file scope** in headers. In `*.cpp`, avoid `using namespace` at file scope; prefer fully qualified names or a **function-local** namespace alias if it improves readability.
- **Output parameters:** Prefer **non-const pointer** for out-parameters so call sites show `&` explicitly (Google convention).

### Classes and memory

- Implement Lime types with a **private implementation class** in an **anonymous namespace** when appropriate; public factories stay in namespace `cortexkernel::...` matching the IDL.
- **No raw owning `new`/`delete`** in application code; use smart pointers and RAII.
- **Rule of Five:** If you add non-trivial ownership, follow the usual rule-of-five/zero discipline.

### Enums and FFI (`LanguageCode`, etc.)

- Prefer **explicit comparisons** to valid enumerators (`if (x == LanguageCode::DE)`) over **`switch`** on `enum class` values that might be invalid if you need a safe default for **unknown** values.
- **Invalid enumerator values** should ideally be prevented **at JNI/Swift/generated glue**; defensive checks in C++ implementation are not a substitute for correct bindings.

### Exceptions

- Google style discourages exceptions in most code paths. This codebase does not use `try`/`catch` in the small hand-written core; prefer clear contracts and (when we adopt them) status types. Do not introduce exceptions without team agreement and binding implications.

### Formatting

- **`clang-format`** is enforced in CI for paths under `source/`, `test/source/`, and `platform/standalone/source/` (see `.github/workflows/ci.yml`). Match the existing `.clang-format` if present, or default LLVM/Google style consistent with CI.

---

## 4. CMake

- **Library targets** (`CortexKernel`, `CortexKernelGreeter`, `CortexKernelConnectorsLiteRT`): put **compiler-specific implementation flags** (e.g. MSVC `/permissive-`) on **`PRIVATE`** unless there is a documented reason to force them on consumers.
- **Test harness** (`test/CMakeLists.txt`): warning and coverage flags may use `PUBLIC` on static libraries **only** to ensure the same strictness when tests link those targets; if adding new consumers of the same targets, reconsider propagation vs `PRIVATE`.
- **Dependency order:** Kernel (full Gluecodium) first; Greeter and LiteRT are **MAIN_ONLY** and link `CortexKernel`—keep this order when adding modules.
- **Version:** Semantic version lives in root `CMakeLists.txt` `project(... VERSION x.y.z)`; bump in one place and keep Android/iOS docs in sync if required by release process.

---

## 5. Tests (`test/`)

- Framework: **doctest**.
- Test names: describe **behavior** (`"CortexKernel hello world"`), not ticket numbers or vague names.
- Link order and targets mirror production: **`CortexKernel` → `CortexKernelGreeter` → `CortexKernelConnectorsLiteRT`** when all are needed.
- Run locally: `cmake -S test -B build/test && cmake --build build/test && ctest --test-dir build/test`.

---

## 6. Standalone CLI (`platform/standalone/`)

- Uses **cxxopts**; keep parsing and domain logic easy to follow.
- Avoid heavy containers for tiny fixed sets (e.g. a handful of language codes); a small helper with **`string_view`** comparisons is preferred over `std::unordered_map` for four entries.

---

## 7. CI expectations (see `.github/workflows/ci.yml`)

- Configure and build the **test** subproject, run **CTest**.
- **`clang-format --dry-run --Werror`** on the C++ paths listed in the workflow.
- **`clang-tidy`** with `compile_commands.json` from the test build on the listed translation units.

Changes that fail format, tidy, or tests should not merge.

---

## 8. Documentation and comments

- **Public API** is primarily the **Lime** files—document behavior there where Gluecodium supports it; C++ implementation comments should explain **non-obvious invariants** or **why** (not restate the code).
- **TODOs:** `// TODO(username): description` or a tracked issue reference—avoid bare `// TODO: fix`.

---

## 9. What not to do

- Do not add **`using namespace`** in headers.
- Do not commit **build artifacts** or **local `compile_commands.json`** (see `.gitignore`).
- Do not change **Gluecodium package / Kotlin package / Swift module** names casually—consumers (Gradle, SPM) depend on them.
- Do not “fix” **snake_case** generated method names to PascalCase in only one language layer without a coordinated IDL/generator strategy.

---

## 10. References

- [Google C++ Style Guide](https://google.github.io/styleguide/cppguide.html)
- [Gluecodium](https://github.com/heremaps/gluecodium)
- Repository **README.md** for architecture and platform layout
