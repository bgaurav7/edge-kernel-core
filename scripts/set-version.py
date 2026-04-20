#!/usr/bin/env python3
"""Bump the CortexKernel semver in CMake, Android gradle.properties, the version test, and the iOS sample pbxproj.

No runtime file reads — values are edited in place. Usage:

  make set-version VERSION=1.2.3
  # or: python3 scripts/set-version.py 1.2.3
"""

from __future__ import annotations

import pathlib
import re
import sys


def semver_to_build_number(semver: str) -> int:
    parts = [int(p) if p.isdigit() else 0 for p in semver.split(".")]
    while len(parts) < 3:
        parts.append(0)
    major, minor, patch = (parts[0], parts[1], parts[2])
    major = min(max(major, 0), 999)
    minor = min(max(minor, 0), 999)
    patch = min(max(patch, 0), 999)
    return major * 1_000_000 + minor * 1_000 + patch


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
    key = "cortexKernelVersion"
    for rel in (
        "platform/android/gradle.properties",
        "samples/android/gradle.properties",
    ):
        path = project_root / rel
        text = path.read_text(encoding="utf-8")
        path.write_text(upsert_gradle_property(text, key, semver), encoding="utf-8")
        print(f"Updated {path}: {key}={semver}")


def patch_test_greeter_version(project_root: pathlib.Path, semver: str) -> None:
    """Keep test/source/greeter.cpp in sync with root CMake project(VERSION …)."""
    path = project_root / "test/source/greeter.cpp"
    text = path.read_text(encoding="utf-8")
    text, n_view = re.subn(
        r'std::string_view\("[0-9]+\.[0-9]+\.[0-9]+"\)',
        f'std::string_view("{semver}")',
        text,
        count=1,
    )
    text, n_str = re.subn(
        r'std::string\("[0-9]+\.[0-9]+\.[0-9]+"\)',
        f'std::string("{semver}")',
        text,
        count=1,
    )
    if n_view != 1 or n_str != 1:
        print(
            f"test/source/greeter.cpp: expected one std::string_view and one std::string "
            f"version literal (got {n_view}, {n_str})",
            file=sys.stderr,
        )
        sys.exit(1)
    path.write_text(text, encoding="utf-8")
    print(f"Updated {path}: Greeter version test literals -> {semver!r}")


def patch_ios_pbxproj(project_root: pathlib.Path, semver: str) -> None:
    build_num = semver_to_build_number(semver)
    pbx = project_root / "samples/ios/CortexKernel.xcodeproj/project.pbxproj"
    text = pbx.read_text(encoding="utf-8")
    text, n_mark = re.subn(
        r'MARKETING_VERSION = "[^"]*";',
        f'MARKETING_VERSION = "{semver}";',
        text,
    )
    text, n_cur = re.subn(
        r"CURRENT_PROJECT_VERSION = [^;]+;",
        f"CURRENT_PROJECT_VERSION = {build_num};",
        text,
    )
    if n_mark == 0 or n_cur == 0:
        print(
            f"pbxproj: expected MARKETING_VERSION and CURRENT_PROJECT_VERSION replacements (got {n_mark}, {n_cur})",
            file=sys.stderr,
        )
        sys.exit(1)
    pbx.write_text(text, encoding="utf-8")
    print(
        f"Updated {pbx}: MARKETING_VERSION={semver!r}, CURRENT_PROJECT_VERSION={build_num}"
    )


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
    patch_test_greeter_version(root, semver)
    patch_ios_pbxproj(root, semver)
    return 0


if __name__ == "__main__":
    raise SystemExit(main())
