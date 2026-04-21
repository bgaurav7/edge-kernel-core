# AGENTS.md — instructions for AI coding assistants

Use this file with **CONVENTIONS.md** (authoritative detail) and **README.md** (architecture and layout).

---

## Before you change code

1. Read **`CONVENTIONS.md`** for C++, CMake, Lime, tests, and CI rules.
2. Identify whether the change belongs in **`idl/**/*.lime`**, **`source/**/*.cpp`**, **CMake**, or platform build files (Gradle, Swift, etc.). API surface changes almost always start in **Lime**, then implementations in **`source/`**.
3. Run or preserve the **test** build path: `cmake -S test -B build/test && cmake --build build/test && ctest --test-dir build/test` (adjust build dir as needed).

---

## Non‑negotiables

- **C++17** only unless the whole project moves forward together.
- **Gluecodium wins** on generated naming (`snake_case` methods, `std::shared_ptr` factories from `make()`, etc.). Do not “Google-style rename” generated APIs in hand-written code alone.
- **No `using namespace` in headers.** Minimize it in `*.cpp`; prefer qualified names.
- **Include order** in `source/**/*.cpp`: generated API header first → blank line → standard library → third party (see CONVENTIONS.md).
- **No raw owning `new`/`delete`** in new code.
- **CMake:** Do not use in-source builds. Prefer **`PRIVATE`** for implementation-only compile flags on library targets unless consumers must see them (see CONVENTIONS.md §4).
- **CI:** Changes under `source/`, `test/source/`, `platform/standalone/source/` must remain **`clang-format`**-clean; listed files must pass **`clang-tidy`** when CI runs.

---

## Effective habits

- **Small diffs:** Touch only what the task needs; do not refactor unrelated modules.
- **Enums crossing FFI:** Treat invalid values as a **binding/IDL** concern; in C++, prefer safe comparisons and documented defaults (see `GreeterImpl.cpp`).
- **Tests:** Use **doctest**; name tests by behavior; link libraries in dependency order (Kernel → Greeter → LiteRT).
- **Standalone:** Prefer small helpers over heavy maps for tiny fixed lookup tables.

---

## Where things live

| Area | Location |
|------|-----------|
| Public API contract | `idl/**/*.lime` |
| C++ implementations | `source/kernel/`, `source/greeter/`, `source/connectors/litert/` |
| C++ unit tests | `test/source/` |
| Root CMake / version / deps | `CMakeLists.txt`, `cmake/` |
| CI | `.github/workflows/ci.yml` |

Generated C++ headers and Kotlin/Swift glue **are not checked in**; they appear under the CMake build directory after configure.

---

## Documentation

- **CONVENTIONS.md** — full engineering rules (Google-aligned + Gluecodium exceptions).
- **README.md** — product architecture, folder tree, platform consumption.
- Do not add redundant top-level docs unless the user asks.

---

## If unsure

- Prefer matching patterns in existing **`source/*/*Impl.cpp`** files.
- When Google style conflicts with Gluecodium output, **document the exception** in the PR or follow **CONVENTIONS.md §2**.
- For Lime syntax or generator options, check **Gluecodium** docs or existing **`idl/`** files rather than inventing constructs.
