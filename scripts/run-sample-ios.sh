#!/usr/bin/env bash
# Build/install the iOS sample on a connected iPhone/iPad when available; otherwise
# use the Simulator. xcframeworks must already exist (make platform i).
#
# Env overrides:
#   IOS_SIMULATOR_NAME  — exact simulator name, e.g. "iPhone 17 Pro"
#   IOS_DEVICE_UDID     — use this physical device UDID (skip auto-detection)
#   IOS_USE_SIMULATOR=1 — never use a physical device; always use Simulator
#   DEVELOPMENT_TEAM    — 10-character Apple Team ID for device builds (or IOS_DEVELOPMENT_TEAM)

set -euo pipefail

SCRIPT_DIR="$(cd "$(dirname "${BASH_SOURCE[0]}")" && pwd)"
ROOT="$(cd "${SCRIPT_DIR}/.." && pwd)"
PROJECT="${ROOT}/samples/ios/CortexKernelBench.xcodeproj"
PBXPROJ="${PROJECT}/project.pbxproj"
SCHEME="CortexKernelBench"
BUNDLE_ID="com.cortexswarm.cortexkernel.bench"
DERIVED="${ROOT}/build/ios-sample"
PREFER_SIM_NAME="${IOS_SIMULATOR_NAME:-}"

MODEL_ID="${MODEL_ID:-gemma-4-e2b}"
MODEL_FILES="${MODEL_FILES:-gemma-4-E2B-it.litertlm}"
MODELS_ROOT="${MODELS_ROOT:-${ROOT}/third_party/models}"
SOURCE_MODEL="${MODELS_ROOT}/${MODEL_ID}/${MODEL_FILES}"
MODEL_BASENAME="$(basename "${MODEL_FILES}")"
IOS_MODEL_SUBDIR="Documents/litertlm"

usage() {
  printf '%s\n' "Usage: $(basename "$0")" >&2
  printf '%s\n' "  Build sample, install on a connected iOS device if available, else Simulator; launch; stream logs." >&2
  printf '%s\n' "  xcframeworks must exist under platforms/ios/XCFrameworks/ (run: make platform i)." >&2
  printf '%s\n' "  Optional: IOS_SIMULATOR_NAME=\"iPhone 17 Pro\" — target a specific simulator when using Simulator." >&2
  printf '%s\n' "  Optional: IOS_DEVICE_UDID=<udid> — target a specific physical device." >&2
  printf '%s\n' "  Optional: IOS_USE_SIMULATOR=1 — force Simulator." >&2
  printf '%s\n' "  Device signing: DEVELOPMENT_TEAM=<id> or IOS_DEVELOPMENT_TEAM=<id>, or set Team in Xcode (project.pbxproj)." >&2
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
# Physical device: first non-placeholder iOS destination from xcodebuild.
# ---------------------------------------------------------------------------
PHYS_UDID=""
PHYS_NAME=""

detect_physical_ios_destination() {
  PHYS_UDID=""
  PHYS_NAME=""
  if [[ -n "${IOS_DEVICE_UDID:-}" ]]; then
    PHYS_UDID="${IOS_DEVICE_UDID}"
    PHYS_NAME="device ${IOS_DEVICE_UDID}"
    return 0
  fi
  local line
  line="$(xcodebuild -project "${PROJECT}" -scheme "${SCHEME}" -showdestinations 2>/dev/null \
    | grep -F '{ platform:iOS,' \
    | grep -v 'iOS Simulator' \
    | grep -v placeholder \
    | grep -v 'error:' \
    | head -1 || true)"
  [[ -z "$line" ]] && return 1
  PHYS_UDID="$(printf '%s' "$line" | grep -oE 'id:[0-9A-Fa-f-]{8,}' | head -1 | cut -d: -f2)"
  PHYS_NAME="$(printf '%s' "$line" | sed -n 's/.*name:\([^,}]*\).*/\1/p' | sed 's/^[[:space:]]*//;s/[[:space:]]*$//')"
  [[ -n "$PHYS_UDID" ]]
}

# Device builds need a development team (CLI: DEVELOPMENT_TEAM, or stored in project.pbxproj).
effective_dev_team() {
  printf '%s' "${DEVELOPMENT_TEAM:-${IOS_DEVELOPMENT_TEAM:-}}"
}

project_has_development_team() {
  [[ -f "$PBXPROJ" ]] && grep -qE 'DEVELOPMENT_TEAM = [A-Za-z0-9]{10};' "$PBXPROJ"
}

can_sign_for_device() {
  [[ -n "$(effective_dev_team)" ]] || project_has_development_team
}

# ---------------------------------------------------------------------------
# Simulator: SDK major match + pick_simulator (sets SIM_UDID, SIM_RESOLVED_NAME)
# ---------------------------------------------------------------------------
_sdk_ver=""
_sdk_major=""

pick_simulator() {
  local prefer_name="$1"
  local simctl_out filtered match_line

  _sdk_ver="$(xcrun --sdk iphonesimulator --show-sdk-version 2>/dev/null || true)"
  _sdk_major="${_sdk_ver%%.*}"

  SIM_UDID=""
  SIM_RESOLVED_NAME=""

  simctl_out="$(xcrun simctl list devices available 2>/dev/null)"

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

  match_line=""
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

run_on_simulator() {
  pick_simulator "${PREFER_SIM_NAME}" || exit 1

  printf '%s\n' "Using Simulator: ${SIM_RESOLVED_NAME} (${SIM_UDID})"

  xcrun simctl boot "${SIM_UDID}" 2>/dev/null || true
  xcrun simctl bootstatus "${SIM_UDID}" -b
  open -a Simulator 2>/dev/null || true

  rm -rf "${DERIVED}"
  mkdir -p "${DERIVED}"

  xcodebuild \
    -project "${PROJECT}" \
    -scheme "${SCHEME}" \
    -configuration Debug \
    -destination "platform=iOS Simulator,id=${SIM_UDID}" \
    -derivedDataPath "${DERIVED}" \
    build

  local app
  app="$(find "${DERIVED}/Build/Products" -maxdepth 2 -name "*.app" -path "*iphonesimulator*" | head -1 || true)"
  if [[ -z "$app" || ! -d "$app" ]]; then
    printf '%s\n' "Built app not found under ${DERIVED}/Build/Products/*iphonesimulator*/" >&2
    exit 1
  fi

  if [[ ! -f "${SOURCE_MODEL}" ]]; then
    printf '%s\n' "ERROR: LiteRT model not found at ${SOURCE_MODEL}" >&2
    printf '%s\n' "Download it first: make download-model" >&2
    exit 1
  fi

  xcrun simctl install booted "${app}"

  local container
  container="$(xcrun simctl get_app_container booted "${BUNDLE_ID}" data)"
  if [[ -z "${container}" || ! -d "${container}" ]]; then
    printf '%s\n' "ERROR: could not resolve Simulator app data container for ${BUNDLE_ID}" >&2
    exit 1
  fi

  mkdir -p "${container}/${IOS_MODEL_SUBDIR}"
  cp "${SOURCE_MODEL}" "${container}/${IOS_MODEL_SUBDIR}/${MODEL_BASENAME}"
  printf '%s\n' "Model staged: ${container}/${IOS_MODEL_SUBDIR}/${MODEL_BASENAME}"

  xcrun simctl launch booted "${BUNDLE_ID}" >/dev/null

  exec command log stream --style compact --predicate 'process == "CortexKernelBench"' --level debug
}

run_on_physical_device() {
  local udid="$1"
  local name="${2:-$1}"

  printf '%s\n' "Using physical device: ${name} (${udid})"

  rm -rf "${DERIVED}"
  mkdir -p "${DERIVED}"

  local team
  team="$(effective_dev_team)"
  local -a xb=(
    xcodebuild
    -project "${PROJECT}"
    -scheme "${SCHEME}"
    -configuration Debug
    -destination "platform=iOS,id=${udid}"
    -derivedDataPath "${DERIVED}"
    -allowProvisioningUpdates
  )
  [[ -n "$team" ]] && xb+=(DEVELOPMENT_TEAM="${team}")
  xb+=(build)
  "${xb[@]}"

  local app
  app="$(find "${DERIVED}/Build/Products/Debug-iphoneos" -maxdepth 1 -name "*.app" -type d 2>/dev/null | head -1 || true)"
  if [[ -z "$app" || ! -d "$app" ]]; then
    app="$(find "${DERIVED}/Build/Products" -type d -name "*.app" | grep -E 'iphoneos' | head -1 || true)"
  fi
  if [[ -z "$app" || ! -d "$app" ]]; then
    printf '%s\n' "Built app not found under ${DERIVED}/Build/Products/*iphoneos*/" >&2
    exit 1
  fi

  if [[ ! -f "${SOURCE_MODEL}" ]]; then
    printf '%s\n' "ERROR: LiteRT model not found at ${SOURCE_MODEL}" >&2
    printf '%s\n' "Download it first: make download-model" >&2
    exit 1
  fi

  if ! command -v xcrun >/dev/null 2>&1; then
    printf '%s\n' "xcrun not found." >&2
    exit 1
  fi

  xcrun devicectl device install app --device "${udid}" "${app}"
  xcrun devicectl device copy to \
    --device "${udid}" \
    --source "${SOURCE_MODEL}" \
    --destination "${IOS_MODEL_SUBDIR}/${MODEL_BASENAME}" \
    --domain-type appDataContainer \
    --domain-identifier "${BUNDLE_ID}"

  printf '%s\n' "Model staged on device: ${IOS_MODEL_SUBDIR}/${MODEL_BASENAME}"

  exec xcrun devicectl device process launch \
    --device "${udid}" \
    --console \
    --activate \
    --terminate-existing \
    "${BUNDLE_ID}"
}

# ---------------------------------------------------------------------------
# Entry
# ---------------------------------------------------------------------------
if [[ "${IOS_USE_SIMULATOR:-}" == "1" ]]; then
  run_on_simulator
elif detect_physical_ios_destination; then
  if can_sign_for_device; then
    run_on_physical_device "${PHYS_UDID}" "${PHYS_NAME}"
  else
    printf '%s\n' "Connected iOS device found, but no signing team is configured for command-line device builds." >&2
    printf '%s\n' "  Set DEVELOPMENT_TEAM (or IOS_DEVELOPMENT_TEAM) to your 10-character Team ID from developer.apple.com / Xcode → Settings → Accounts," >&2
    printf '%s\n' "  or open ${PROJECT} in Xcode, select the CortexKernelBench target → Signing & Capabilities → Team, then re-run." >&2
    printf '%s\n' "Falling back to Simulator." >&2
    run_on_simulator
  fi
else
  printf '%s\n' "No physical iOS device in xcodebuild destinations; using Simulator."
  run_on_simulator
fi
