#!/usr/bin/env bash
# Build/install the iOS sample on the Simulator (xcframeworks must already exist: make platform i).
# Picks a Simulator from xcrun simctl, matching the active Xcode SDK major version.
# Boots it, waits until ready, then runs xcodebuild / simctl install / log stream.
#
# Env overrides:
#   IOS_SIMULATOR_NAME  — exact simulator name, e.g. "iPhone 17 Pro"

set -euo pipefail

SCRIPT_DIR="$(cd "$(dirname "${BASH_SOURCE[0]}")" && pwd)"
ROOT="$(cd "${SCRIPT_DIR}/.." && pwd)"
PROJECT="${ROOT}/samples/ios/CortexKernel.xcodeproj"
SCHEME="CortexKernelDemo"
BUNDLE_ID="com.cortexswarm.cortexkernel.bench"
DERIVED="${ROOT}/build/ios-sample"
PREFER_SIM_NAME="${IOS_SIMULATOR_NAME:-}"

MODEL_REPO="${MODEL_REPO:-litert-community/gemma-4-E2B-it-litert-lm}"
MODEL_FILES="${MODEL_FILES:-gemma-4-E2B-it.litertlm}"
MODELS_ROOT="${MODELS_ROOT:-${ROOT}/third_party/models}"
if [[ -z "${MODEL_DIR_NAME:-}" ]]; then
  MODEL_DIR_NAME="$(printf '%s' "${MODEL_REPO}" | sed 's|/|__|g')"
fi
SOURCE_MODEL="${MODELS_ROOT}/${MODEL_DIR_NAME}/${MODEL_FILES}"
MODEL_BASENAME="$(basename "${MODEL_FILES}")"
IOS_MODEL_SUBDIR="Documents/litertlm"

usage() {
  printf '%s\n' "Usage: $(basename "$0")" >&2
  printf '%s\n' "  Build sample, install on iOS Simulator, launch, stream logs." >&2
  printf '%s\n' "  xcframeworks must exist under platforms/ios/XCFrameworks/ (run: make platform i)." >&2
  printf '%s\n' "  Optional: IOS_SIMULATOR_NAME=\"iPhone 17 Pro\" to target a specific device." >&2
}

if [[ "${1:-}" == "-h" || "${1:-}" == "--help" ]]; then usage; exit 0; fi

if ! command -v xcodebuild >/dev/null 2>&1; then
  printf '%s\n' "xcodebuild not found; install Xcode." >&2
  exit 1
fi

xcframeworks="${ROOT}/platforms/ios/XCFrameworks"
if [[ ! -d "$xcframeworks" ]] || [[ -z "$(find "$xcframeworks" -maxdepth 1 -name "*.xcframework" 2>/dev/null | head -1)" ]]; then
  printf '%s\n' "Missing xcframeworks under ${xcframeworks}; run: make platform i" >&2
  exit 1
fi

# ---------------------------------------------------------------------------
# Determine active Xcode iOS SDK major version (e.g. "26" from "26.2").
# We filter simctl devices to the matching iOS major so we don't hand Xcode
# a simulator on an incompatible runtime (e.g. iOS 18 sim with Xcode 26).
# ---------------------------------------------------------------------------
_sdk_ver="$(xcrun --sdk iphonesimulator --show-sdk-version 2>/dev/null || true)"
_sdk_major="${_sdk_ver%%.*}"

# ---------------------------------------------------------------------------
# pick_simulator: sets SIM_UDID and SIM_RESOLVED_NAME
#
# Queries simctl, restricts to the iOS section matching _sdk_major (if known),
# then picks the first iPhone — or the one matching PREFER_SIM_NAME.
# ---------------------------------------------------------------------------
SIM_UDID=""
SIM_RESOLVED_NAME=""

pick_simulator() {
  local prefer_name="$1"
  local simctl_out filtered match_line

  simctl_out="$(xcrun simctl list devices available 2>/dev/null)"

  # Filter to the SDK-major iOS section so we don't pick an incompatible runtime.
  if [[ -n "${_sdk_major}" ]]; then
    filtered="$(printf '%s' "$simctl_out" | awk -v maj="${_sdk_major}" '
      /^-- iOS /  { in_sec = ($0 ~ ("^-- iOS " maj "[. -]")); next }
      /^-- /      { in_sec = 0; next }
      in_sec      { print }
    ')"
    if [[ -z "$(printf '%s' "$filtered" | grep -m1 "iPhone" || true)" ]]; then
      printf '%s\n' "No iOS ${_sdk_major} iPhone Simulator found." >&2
      printf '%s\n' "Install the iOS ${_sdk_major} runtime: Xcode → Settings → Platforms." >&2
      return 1
    fi
  else
    filtered="$simctl_out"
  fi

  if [[ -n "$prefer_name" ]]; then
    match_line="$(printf '%s' "$filtered" | grep "iPhone" | grep -F "${prefer_name}" | head -1 || true)"
    if [[ -z "$match_line" ]]; then
      printf '%s\n' "No iOS ${_sdk_major} Simulator named '${prefer_name}'; using first available iPhone." >&2
    fi
  fi
  if [[ -z "${match_line:-}" ]]; then
    match_line="$(printf '%s' "$filtered" | grep "iPhone" | head -1 || true)"
  fi
  if [[ -z "$match_line" ]]; then
    printf '%s\n' "No iPhone Simulator available for iOS ${_sdk_major}." >&2
    return 1
  fi

  SIM_UDID="$(printf '%s' "$match_line" | grep -oE '[A-F0-9-]{36}' | head -1 || true)"
  SIM_RESOLVED_NAME="$(printf '%s' "$match_line" | sed 's/ (.*$//' | sed 's/^[[:space:]]*//' | sed 's/[[:space:]]*$//')"

  if [[ -z "$SIM_UDID" ]]; then
    printf '%s\n' "Could not parse UDID from simctl output: ${match_line}" >&2
    return 1
  fi
}

pick_simulator "${PREFER_SIM_NAME}" || exit 1

printf '%s\n' "Using Simulator: ${SIM_RESOLVED_NAME} (${SIM_UDID})"

xcrun simctl boot "${SIM_UDID}" 2>/dev/null || true
xcrun simctl bootstatus "${SIM_UDID}" -b
open -a Simulator 2>/dev/null || true

rm -rf "${DERIVED}"
mkdir -p "${DERIVED}"

# The simulator must be booted (done above) before xcodebuild can resolve it by UDID.
# Xcode 26+ only lists destinations for booted simulators; the generic placeholder
# destinations are rejected when OS:latest is implicitly appended by xcodebuild.
xcodebuild \
  -project "${PROJECT}" \
  -scheme "${SCHEME}" \
  -configuration Debug \
  -destination "platform=iOS Simulator,id=${SIM_UDID}" \
  -derivedDataPath "${DERIVED}" \
  build

APP="$(find "${DERIVED}/Build/Products" -maxdepth 2 -name "*.app" -path "*iphonesimulator*" | head -1 || true)"
if [[ -z "$APP" || ! -d "$APP" ]]; then
  printf '%s\n' "Built app not found under ${DERIVED}/Build/Products/*iphonesimulator*/" >&2
  exit 1
fi

if [[ ! -f "${SOURCE_MODEL}" ]]; then
  printf '%s\n' "ERROR: LiteRT model not found at ${SOURCE_MODEL}" >&2
  printf '%s\n' "Download it first: make download-model" >&2
  exit 1
fi

xcrun simctl install booted "${APP}"

CONTAINER="$(xcrun simctl get_app_container booted "${BUNDLE_ID}" data)"
if [[ -z "${CONTAINER}" || ! -d "${CONTAINER}" ]]; then
  printf '%s\n' "ERROR: could not resolve Simulator app data container for ${BUNDLE_ID}" >&2
  exit 1
fi

mkdir -p "${CONTAINER}/${IOS_MODEL_SUBDIR}"
cp "${SOURCE_MODEL}" "${CONTAINER}/${IOS_MODEL_SUBDIR}/${MODEL_BASENAME}"
printf '%s\n' "Model staged: ${CONTAINER}/${IOS_MODEL_SUBDIR}/${MODEL_BASENAME}"

xcrun simctl launch booted "${BUNDLE_ID}" >/dev/null

exec log stream --style compact --predicate 'process == "CortexKernelDemo"' --level debug
