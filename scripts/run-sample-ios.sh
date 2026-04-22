#!/usr/bin/env bash
# Build/install the iOS sample on the Simulator (xcframeworks must already exist: make platform i).
# Picks a Simulator UDID from `xcodebuild -showdestinations` (same set Xcode will build for),
# boots it, waits until ready, then xcodebuild / simctl / log stream.

set -euo pipefail

SCRIPT_DIR="$(cd "$(dirname "${BASH_SOURCE[0]}")" && pwd)"
ROOT="$(cd "${SCRIPT_DIR}/.." && pwd)"
PROJECT="${ROOT}/samples/ios/CortexKernel.xcodeproj"
SCHEME="CortexKernelDemo"
BUNDLE_ID="com.cortexswarm.cortexkernel.demo"
DERIVED="${ROOT}/build/ios-sample"
# Optional: exact simulator name as shown by Xcode, e.g. iPhone 17. If unset, first iPhone Simulator from xcodebuild.
SIM_NAME="${IOS_SIMULATOR_NAME:-}"

usage() {
  printf '%s\n' "Usage: $(basename "$0")" >&2
  printf '%s\n' "  Build sample, install on iOS Simulator, launch, stream logs. xcframeworks must exist under platforms/ios/XCFrameworks/." >&2
  printf '%s\n' "  Optional: IOS_SIMULATOR_NAME (e.g. iPhone 17). Default: first iPhone Simulator destination from xcodebuild -showdestinations." >&2
}

if [[ "${1:-}" == "-h" || "${1:-}" == "--help" ]]; then
  usage
  exit 0
fi

if ! command -v xcodebuild >/dev/null 2>&1; then
  printf '%s\n' "xcodebuild not found; install Xcode command-line tools." >&2
  exit 1
fi

xcframeworks="${ROOT}/platforms/ios/XCFrameworks"
if [[ ! -d "$xcframeworks" ]] || [[ -z "$(find "$xcframeworks" -maxdepth 1 -name "*.xcframework" 2>/dev/null | head -1)" ]]; then
  printf '%s\n' "Missing xcframeworks under ${xcframeworks}; run: make platform i" >&2
  exit 1
fi

# Use the same destination list xcodebuild will accept (avoids simctl-only UDIDs that xcodebuild cannot use).
pick_simulator_udid() {
  local prefer_name="$1"
  local out line id
  out="$(xcodebuild -project "${PROJECT}" -scheme "${SCHEME}" -sdk iphonesimulator -showdestinations 2>/dev/null)" || return 1
  if [[ -n "$prefer_name" ]]; then
    line="$(printf '%s' "$out" | grep "platform:iOS Simulator" | grep "name:${prefer_name}" | head -1 || true)"
    if [[ -n "$line" ]]; then
      id="$(printf '%s' "$line" | grep -oE 'id:[A-F0-9-]{36}' | head -1)"
      id="${id#id:}"
      if [[ -n "$id" ]]; then
        printf '%s' "$id"
        return 0
      fi
    fi
    printf '%s\n' "No Simulator named '${prefer_name}' in xcodebuild destinations; trying any iPhone Simulator." >&2
  fi
  line="$(printf '%s' "$out" | grep "platform:iOS Simulator" | grep "name:iPhone" | head -1 || true)"
  if [[ -n "$line" ]]; then
    id="$(printf '%s' "$line" | grep -oE 'id:[A-F0-9-]{36}' | head -1)"
    id="${id#id:}"
    if [[ -n "$id" ]]; then
      printf '%s' "$id"
      return 0
    fi
  fi
  return 1
}

UDID="$(pick_simulator_udid "${SIM_NAME}")" || {
  printf '%s\n' "No suitable iOS Simulator destination from xcodebuild -showdestinations (need an iPhone Simulator)." >&2
  exit 1
}

printf '%s\n' "Using Simulator UDID ${UDID}"

xcrun simctl boot "${UDID}" 2>/dev/null || true
# Block until SpringBoard is up; avoids xcodebuild racing a half-booted device.
xcrun simctl bootstatus "${UDID}" -b
open -a Simulator 2>/dev/null || true

rm -rf "${DERIVED}"
mkdir -p "${DERIVED}"

xcodebuild \
  -project "${PROJECT}" \
  -scheme "${SCHEME}" \
  -configuration Debug \
  -sdk iphonesimulator \
  -destination "id=${UDID}" \
  -derivedDataPath "${DERIVED}" \
  build

APP="${DERIVED}/Build/Products/Debug-iphonesimulator/CortexKernelDemo.app"
if [[ ! -d "$APP" ]]; then
  printf '%s\n' "Expected app at ${APP}" >&2
  exit 1
fi

xcrun simctl install booted "${APP}"
xcrun simctl launch booted "${BUNDLE_ID}" >/dev/null

exec log stream --style compact --predicate 'process == "CortexKernelDemo"' --level debug
