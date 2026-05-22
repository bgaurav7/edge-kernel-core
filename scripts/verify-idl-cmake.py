#!/usr/bin/env python3
# Copyright (C) 2026 CortexKernel contributors. SPDX-License-Identifier: Apache-2.0
"""Verify idl/**/*.lime files match gluecodium_target_lime_sources in CMake."""

from __future__ import annotations

import re
import sys
from pathlib import Path

REPO_ROOT = Path(__file__).resolve().parent.parent

CMAKE_MODULES = {
    "core": REPO_ROOT / "src/core/CMakeLists.txt",
    "memory": REPO_ROOT / "src/memory/inmemory/CMakeLists.txt",
    "litertlm": REPO_ROOT / "src/ai/litertlm/CMakeLists.txt",
}

MEMORY_ONLY = {"idl/memory/Memory.lime"}
LITERTLM_ONLY = {"idl/ai/litertlm/LiteRtLm.lime"}
EXCLUDED_FROM_CORE = MEMORY_ONLY | LITERTLM_ONLY

LIME_PATTERN = re.compile(r'idl/[^"\s]+\.lime')


def parse_cmake_lime_paths(cmake_file: Path) -> set[str]:
    text = cmake_file.read_text(encoding="utf-8")
    found: set[str] = set()
    for line in text.splitlines():
        for match in LIME_PATTERN.findall(line):
            found.add(match.replace("\\", "/"))
    return found


def collect_idl_on_disk() -> set[str]:
    idl_dir = REPO_ROOT / "idl"
    return {
        str(p.relative_to(REPO_ROOT)).replace("\\", "/")
        for p in idl_dir.rglob("*.lime")
    }


def main() -> int:
    core_cmake = parse_cmake_lime_paths(CMAKE_MODULES["core"])
    memory_cmake = parse_cmake_lime_paths(CMAKE_MODULES["memory"])
    litertlm_cmake = parse_cmake_lime_paths(CMAKE_MODULES["litertlm"])

    on_disk = collect_idl_on_disk()
    errors: list[str] = []

    expected_core = on_disk - EXCLUDED_FROM_CORE
    if core_cmake != expected_core:
        missing = sorted(expected_core - core_cmake)
        extra = sorted(core_cmake - expected_core)
        if missing:
            errors.append(
                "CortexKernelCore CMake missing .lime files:\n  "
                + "\n  ".join(missing)
            )
        if extra:
            errors.append(
                "CortexKernelCore CMake lists unknown/extra .lime paths:\n  "
                + "\n  ".join(extra)
            )

    if memory_cmake != MEMORY_ONLY:
        errors.append(
            f"CortexKernelMemory CMake expected {sorted(MEMORY_ONLY)}, "
            f"got {sorted(memory_cmake)}"
        )

    if litertlm_cmake != LITERTLM_ONLY:
        errors.append(
            f"CortexKernelAiLiteRtLm CMake expected {sorted(LITERTLM_ONLY)}, "
            f"got {sorted(litertlm_cmake)}"
        )

    all_cmake = core_cmake | memory_cmake | litertlm_cmake
    orphan_cmake = sorted(all_cmake - on_disk)
    if orphan_cmake:
        errors.append(
            "CMake references .lime files not on disk:\n  "
            + "\n  ".join(orphan_cmake)
        )

    unlisted = sorted(on_disk - all_cmake)
    if unlisted:
        errors.append(
            "On-disk .lime files not listed in any CMake module:\n  "
            + "\n  ".join(unlisted)
        )

    if errors:
        print("IDL / CMake verification FAILED:\n", file=sys.stderr)
        for err in errors:
            print(err, file=sys.stderr)
            print(file=sys.stderr)
        return 1

    print(
        f"OK: {len(on_disk)} .lime files match CMake "
        f"(core={len(core_cmake)}, memory={len(memory_cmake)}, "
        f"litertlm={len(litertlm_cmake)})"
    )
    return 0


if __name__ == "__main__":
    sys.exit(main())
