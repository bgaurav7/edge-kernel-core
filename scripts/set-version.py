#!/usr/bin/env python3
"""Bump the EdgeKernel semver in CMake and the Android library gradle.properties.

No runtime file reads — values are edited in place. Usage:

  make set-version VERSION=1.2.3
  # or: python3 scripts/set-version.py 1.2.3
"""

from __future__ import annotations

import pathlib
import re
import sys


def upsert_gradle_property(text: str, key: str, value: str) -> str:
    line = f"{key}={value}"
    pattern = re.compile(rf"^{re.escape(key)}=.*$", re.MULTILINE)
    if pattern.search(text):
        return pattern.sub(line, text, count=1)
    return text.rstrip() + "\n\n" + line + "\n"


def patch_cmake(project_root: pathlib.Path, semver: str) -> None:
    path = project_root / "CMakeLists.txt"
    text = path.read_text(encoding="utf-8")
    # Replace project(VERSION …) — keep multiline project() form.
    new_text, n = re.subn(
        r"(\n\s*VERSION\s+)([^\s]+)(\s*\n\s*LANGUAGES CXX\))",
        rf"\g<1>{semver}\g<3>",
        text,
        count=1,
    )
    if n != 1:
        print("Could not patch CMakeLists.txt project(VERSION …)", file=sys.stderr)
        sys.exit(1)
    path.write_text(new_text, encoding="utf-8")
    print(f"Updated {path}: project VERSION {semver}")


def patch_gradle_props(project_root: pathlib.Path, semver: str) -> None:
    key = "edgeKernelVersion"
    for rel in (
        "platforms/android/gradle.properties",
    ):
        path = project_root / rel
        text = path.read_text(encoding="utf-8")
        path.write_text(upsert_gradle_property(text, key, semver), encoding="utf-8")
        print(f"Updated {path}: {key}={semver}")


def main() -> int:
    if len(sys.argv) != 2:
        print("Usage: set-version.py <semver>", file=sys.stderr)
        print('Example: make set-version VERSION=1.2.3', file=sys.stderr)
        return 1
    semver = sys.argv[1].strip()
    if not re.fullmatch(r"\d+\.\d+\.\d+", semver):
        print(
            f"Expected semver like 1.2.3 (three dot-separated integers), got {semver!r}",
            file=sys.stderr,
        )
        return 1
    root = pathlib.Path(__file__).resolve().parents[1]
    patch_cmake(root, semver)
    patch_gradle_props(root, semver)
    return 0


if __name__ == "__main__":
    raise SystemExit(main())
