#!/usr/bin/env bash
# Verify a published EdgeKernel release by building tiny consumer fixtures
# against only published artifacts (Maven Central AARs, the Swift package URL).
#
# usage: check-release-package.sh <X.Y.Z> [android|ios] [--dry-run]
#
# Exits 0 when every requested platform check passes, 1 when a check fails,
# and 2 on usage errors (missing or malformed version, unknown platform).
set -uo pipefail

usage() {
  echo "usage: check-release-package.sh <X.Y.Z> [android|ios] [--dry-run]" >&2
}

fail() {
  echo "error: $1" >&2
}

script_root="$(cd "$(dirname "$0")/.." && pwd -P)"

version=""
want_android=0
want_ios=0
dry_run=0
positional_only=0
while (($# > 0)); do
  if [[ "$positional_only" -eq 0 ]]; then
    case "$1" in
      android)
        want_android=1
        shift
        continue
        ;;
      ios)
        want_ios=1
        shift
        continue
        ;;
      --dry-run)
        dry_run=1
        shift
        continue
        ;;
      -h|--help)
        usage
        exit 0
        ;;
      --)
        positional_only=1
        shift
        continue
        ;;
      -*)
        fail "unknown option: $1"
        usage
        exit 2
        ;;
    esac
  fi
  case "$1" in
    android)
      want_android=1
      ;;
    ios)
      want_ios=1
      ;;
    *)
      if [[ -n "$version" ]]; then
        fail "unexpected argument: $1"
        usage
        exit 2
      fi
      version="$1"
      ;;
  esac
  shift
done

[[ -n "$version" ]] || { fail "missing version (expected X.Y.Z)"; usage; exit 2; }
[[ "$version" =~ ^[0-9]+\.[0-9]+\.[0-9]+$ ]] || {
  fail "invalid version '$version': expected X.Y.Z without a leading v"
  usage
  exit 2
}
if [[ "$want_android" -eq 0 && "$want_ios" -eq 0 ]]; then
  want_android=1
  want_ios=1
fi

android_fixture="$script_root/release-check/android"
ios_fixture="$script_root/release-check/ios"

dry_run_plan() {
  if [[ "$want_android" -eq 1 ]]; then
    echo "would run: [android] cp -R \"$android_fixture\" \"<tmpdir>/android\""
    echo "would run: [android] (cd \"<tmpdir>/android\" && ./gradlew -PedgeKernelVersion=$version --refresh-dependencies :app:assembleRelease)"
  fi
  if [[ "$want_ios" -eq 1 ]]; then
    echo "would run: [ios] cp -R \"$ios_fixture\" \"<tmpdir>/ios\""
    echo "would run: [ios] (cd \"<tmpdir>/ios\" && sed \"s/@VERSION@/$version/g\" Package.swift.in > Package.swift)"
    echo "would run: [ios] (cd \"<tmpdir>/ios\" && swift package resolve)"
    echo "would run: [ios] (cd \"<tmpdir>/ios\" && xcodebuild -scheme ReleaseCheck -destination 'generic/platform=iOS Simulator' ARCHS=arm64 build)"
  fi
}

if [[ "$dry_run" -eq 1 ]]; then
  dry_run_plan
  exit 0
fi

run_android() {
  local workdir="$1"
  local log="$workdir/android-check.log"
  cp -R "$android_fixture" "$workdir/android" || { fail "cannot stage android fixture"; return 1; }
  if (cd "$workdir/android" && ./gradlew -PedgeKernelVersion="$version" --refresh-dependencies :app:assembleRelease >"$log" 2>&1); then
    echo "release check ok: android $version"
    return 0
  fi
  fail "android release check failed for $version"
  tail -n 30 "$log" >&2 || true
  return 1
}

run_ios() {
  local workdir="$1"
  if [[ "$(uname)" != "Darwin" ]]; then
    fail "ios release check requires macOS (xcodebuild is not available on $(uname))"
    return 1
  fi
  local log="$workdir/ios-check.log"
  cp -R "$ios_fixture" "$workdir/ios" || { fail "cannot stage ios fixture"; return 1; }
  sed "s/@VERSION@/$version/g" "$workdir/ios/Package.swift.in" > "$workdir/ios/Package.swift" \
    || { fail "cannot substitute version into ios manifest"; return 1; }
  # arm64 only: the simulator slice has no x86_64 (spec decision 6).
  rm -f "$workdir/ios/Package.swift.in"
  if (cd "$workdir/ios" && swift package resolve >"$log" 2>&1 \
      && xcodebuild -scheme ReleaseCheck -destination 'generic/platform=iOS Simulator' ARCHS=arm64 build >>"$log" 2>&1); then
    echo "release check ok: ios $version"
    return 0
  fi
  fail "ios release check failed for $version"
  tail -n 30 "$log" >&2 || true
  return 1
}

status=0
workdir=""
if [[ "$want_android" -eq 1 || "$want_ios" -eq 1 ]]; then
  workdir="$(mktemp -d)" || { fail "cannot create temporary directory"; exit 1; }
fi
if [[ "$want_android" -eq 1 ]]; then
  run_android "$workdir" || status=1
fi
if [[ "$want_ios" -eq 1 ]]; then
  run_ios "$workdir" || status=1
fi
if [[ -n "$workdir" ]]; then
  rm -rf "$workdir"
fi
exit "$status"
