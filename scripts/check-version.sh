#!/usr/bin/env bash
# Release version check: the tag must equal the version in every file
# `make set-version` patches (CMake and the Android library gradle.properties).
#
# usage: scripts/check-version.sh [--root DIR] [--no-tag] [TAG]
#
# Exits 0 when every source agrees, 1 on any mismatch, missing or
# unparsable file, and 2 on usage errors (bad tag, bad root, or a
# missing tag without --no-tag).
set -uo pipefail

usage() {
  echo "usage: check-version.sh [--root DIR] [--no-tag] [TAG]" >&2
}

script_root="$(cd "$(dirname "$0")/.." && pwd -P)"
root="$script_root"
no_tag=0
tag=""

while (($# > 0)); do
  case "$1" in
    --root)
      [[ $# -ge 2 ]] || { echo "error: --root needs a directory argument" >&2; usage; exit 2; }
      root="$2"
      shift 2
      ;;
    --root=*)
      root="${1#--root=}"
      shift
      ;;
    --no-tag)
      no_tag=1
      shift
      ;;
    -h|--help)
      usage
      exit 0
      ;;
    --)
      shift
      while (($# > 0)); do
        [[ -z "$tag" ]] || { echo "error: too many arguments" >&2; usage; exit 2; }
        tag="$1"
        shift
      done
      ;;
    -*)
      echo "error: unknown option: $1" >&2
      usage
      exit 2
      ;;
    *)
      [[ -z "$tag" ]] || { echo "error: too many arguments" >&2; usage; exit 2; }
      tag="$1"
      shift
      ;;
  esac
done

if [[ "$no_tag" -eq 1 ]]; then
  [[ -z "$tag" ]] || { echo "error: TAG must not be given together with --no-tag" >&2; usage; exit 2; }
else
  [[ -n "$tag" ]] || { echo "error: missing TAG (expected vX.Y.Z, or pass --no-tag)" >&2; usage; exit 2; }
  raw_tag="$tag"
  case "$tag" in
    v*) tag="${tag#v}" ;;
  esac
  if [[ ! "$tag" =~ ^[0-9]+\.[0-9]+\.[0-9]+$ ]]; then
    echo "error: invalid TAG '${raw_tag}': expected vX.Y.Z (e.g. v0.1.0)" >&2
    exit 2
  fi
fi

[[ -n "$root" ]] || { echo "error: --root needs a directory argument" >&2; usage; exit 2; }
[[ -d "$root" ]] || { echo "error: root directory not found: $root" >&2; exit 2; }

is_semver() {
  [[ "$1" =~ ^[0-9]+\.[0-9]+\.[0-9]+$ ]]
}

cmake_version_for() { # <file>: VERSION value inside project(...)
  awk '
    /project[[:space:]]*\(/ { in_project = 1 }
    in_project && /^[[:space:]]*VERSION[[:space:]]+/ { print $2; exit }
    in_project && /\)/ { in_project = 0 }
  ' "$1"
}

gradle_version_for() { # <file>: edgeKernelVersion value
  grep '^edgeKernelVersion=' "$1" 2>/dev/null \
    | head -n 1 \
    | sed 's/^edgeKernelVersion=//; s/\r//g; s/^[[:space:]]*//; s/[[:space:]]*$//'
}

status=0

cmake_rel="CMakeLists.txt"
android_rel="platforms/android/gradle.properties"

compare_to_expected() { # <rel> <version> <expected>
  local rel="$1" version="$2" expected="$3"
  if [[ "$version" == "$expected" ]]; then
    echo "ok $rel $version"
  else
    echo "MISMATCH $rel has $version, expected $expected"
    status=1
  fi
}

# 1. CMake project(VERSION ...): also the --no-tag reference version.
cmake_version=""
if [[ ! -f "$root/$cmake_rel" ]]; then
  echo "MISSING $cmake_rel"
  status=1
else
  cmake_version="$(cmake_version_for "$root/$cmake_rel")"
  if ! is_semver "$cmake_version"; then
    echo "UNPARSABLE $cmake_rel"
    cmake_version=""
    status=1
  fi
fi

if [[ "$no_tag" -eq 1 ]]; then
  expected="$cmake_version"
else
  expected="$tag"
fi

if [[ -n "$cmake_version" ]]; then
  compare_to_expected "$cmake_rel" "$cmake_version" "$expected"
fi

# 2. Android gradle.properties.
check_gradle() { # <rel>
  local rel="$1" path="$root/$1" version=""
  if [[ ! -f "$path" ]]; then
    echo "MISSING $rel"
    status=1
    return
  fi
  version="$(gradle_version_for "$path")"
  if ! is_semver "$version"; then
    echo "UNPARSABLE $rel"
    status=1
    return
  fi
  compare_to_expected "$rel" "$version" "$expected"
}

check_gradle "$android_rel"

if [[ "$status" -eq 0 ]]; then
  echo "version ok: $expected"
fi
exit "$status"
