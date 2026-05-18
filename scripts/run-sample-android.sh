#!/usr/bin/env bash
# Install/run the Android sample (requires cortexkernel-core AARs in Maven Local: make platform a).
# Starts an emulator if none is connected, launches the app, then foreground adb logcat.

set -euo pipefail

SCRIPT_DIR="$(cd "$(dirname "${BASH_SOURCE[0]}")" && pwd)"
ROOT="$(cd "${SCRIPT_DIR}/.." && pwd)"
APP_ID="com.cortexswarm.cortexkernel.bench"
MAIN_ACTIVITY="${APP_ID}/.MainActivity"
SAMPLE_ANDROID="${ROOT}/samples/android"

MODEL_ID="${MODEL_ID:-gemma-4-e2b}"
MODEL_FILES="${MODEL_FILES:-gemma-4-E2B-it.litertlm}"
MODELS_ROOT="${MODELS_ROOT:-${ROOT}/third_party/models}"
SOURCE_MODEL="${MODELS_ROOT}/${MODEL_ID}/${MODEL_FILES}"
MODEL_DEST_SUBDIR="litertlm"

usage() {
  printf '%s\n' "Usage: $(basename "$0")" >&2
  printf '%s\n' "  Builds :app:assembleDebug, installs with adb -s \$ANDROID_SERIAL, launches, logcat." >&2
  printf '%s\n' "  Prerequisites: make platform a (Maven Local AARs), Gluecodium in Maven Local, ANDROID_HOME." >&2
  printf '%s\n' "  Installs in place by default; auto-uninstalls only for install errors that require it." >&2
}

if [[ "${1:-}" == "-h" || "${1:-}" == "--help" ]]; then
  usage
  exit 0
fi

if [[ ! -x "${SAMPLE_ANDROID}/gradlew" ]]; then
  printf '%s\n' "Missing ${SAMPLE_ANDROID}/gradlew" >&2
  exit 1
fi

if ! command -v adb >/dev/null 2>&1; then
  printf '%s\n' "adb not found; install Android SDK platform-tools." >&2
  exit 1
fi

adb start-server >/dev/null 2>&1 || true

android_home() {
  if [[ -n "${ANDROID_HOME:-}" ]]; then
    printf '%s' "${ANDROID_HOME}"
  elif [[ -n "${ANDROID_SDK_ROOT:-}" ]]; then
    printf '%s' "${ANDROID_SDK_ROOT}"
  else
    printf '%s\n' "Set ANDROID_HOME or ANDROID_SDK_ROOT." >&2
    exit 1
  fi
}

first_avd_name() {
  local home emu first
  home="$(android_home)"
  emu="${home}/emulator/emulator"
  if [[ ! -x "$emu" ]]; then
    printf '%s\n' "No emulator binary at ${emu}" >&2
    exit 1
  fi
  first="$("$emu" -list-avds 2>/dev/null | head -1)"
  if [[ -z "$first" ]]; then
    printf '%s\n' "No AVDs found; create one in Android Studio (AVD Manager)." >&2
    exit 1
  fi
  printf '%s' "$first"
}

has_ready_device() {
  adb devices 2>/dev/null | tr -d '\r' | awk 'NR>1 && NF>=2 && $2=="device"{found=1} END{exit found?0:1}'
}

has_any_emulator_entry() {
  adb devices 2>/dev/null | tr -d '\r' | awk 'NR>1 && NF>=1 && $1 ~ /^emulator-/{found=1} END{exit found?0:1}'
}

is_avd_running() {
  local avd="$1"
  if command -v pgrep >/dev/null 2>&1; then
    pgrep -f "emulator.*-avd[[:space:]]+${avd}(\\b|$)" >/dev/null 2>&1
  else
    return 1
  fi
}

# Prefer emulator-* when multiple devices are connected.
resolve_adb_serial() {
  local line
  line="$(adb devices 2>/dev/null | tr -d '\r' | awk 'NR>1 && NF>=2 && $2=="device" && $1 ~ /^emulator-/{print $1; exit}')"
  if [[ -n "$line" ]]; then
    printf '%s' "$line"
    return 0
  fi
  line="$(adb devices 2>/dev/null | tr -d '\r' | awk 'NR>1 && NF>=2 && $2=="device"{print $1; exit}')"
  if [[ -n "$line" ]]; then
    printf '%s' "$line"
    return 0
  fi
  return 1
}

export_android_serial() {
  local s
  if ! s="$(resolve_adb_serial)"; then
    return 1
  fi
  export ANDROID_SERIAL="$s"
}

# Poll until adb lists at least one device in "device" state (max attempts, 1s apart).
wait_for_android_serial() {
  local max="$1"
  local _
  for _ in $(seq 1 "${max}"); do
    export_android_serial && return 0
    sleep 1
  done
  return 1
}

wait_for_boot_completed() {
  if [[ -z "${ANDROID_SERIAL:-}" ]]; then
    return 1
  fi
  # shellcheck disable=SC2016
  adb shell 'while [ "$(getprop sys.boot_completed)" != "1" ]; do sleep 1; done' >/dev/null 2>&1 || true
}

start_emulator_if_needed() {
  if has_ready_device; then
    return 0
  fi
  local home emu first
  home="$(android_home)"
  emu="${home}/emulator/emulator"
  first="$(first_avd_name)"
  # Avoid restarting a live emulator when adb is temporarily disconnected/offline.
  if is_avd_running "$first"; then
    return 0
  fi
  printf '%s\n' "Starting emulator AVD: ${first}"
  nohup "$emu" -avd "$first" >/dev/null 2>&1 < /dev/null &
}

# After Gradle, adb may briefly omit "device" for a still-running AVD — wait before spawning another emulator.
ensure_adb_target() {
  local max_reconnect="${CORTEX_SAMPLE_ADB_RECONNECT_SEC:-25}"
  local avd
  avd="$(first_avd_name)"
  export_android_serial && return 0
  # If emulator process exists (or adb still lists emulator rows), wait for adb to recover first.
  if has_any_emulator_entry || is_avd_running "$avd"; then
    printf '%s\n' "No adb device after build; waiting up to ${max_reconnect}s for reconnect (CORTEX_SAMPLE_ADB_RECONNECT_SEC overrides)..." >&2
    if wait_for_android_serial "${max_reconnect}"; then
      return 0
    fi
  fi
  printf '%s\n' "Starting emulator if none connected..." >&2
  start_emulator_if_needed
  if wait_for_android_serial 120; then
    wait_for_boot_completed || true
    return 0
  fi
  printf '%s\n' "No device ready. Run: adb devices" >&2
  return 1
}

stage_model() {
  local model_src="${SOURCE_MODEL}"
  local model_name
  model_name="$(basename "${model_src}")"
  local device_dest="/data/data/${APP_ID}/files/${MODEL_DEST_SUBDIR}/${model_name}"
  local tmp="/data/local/tmp/ck_${model_name}"

  if [[ ! -f "${model_src}" ]]; then
    printf '%s\n' "WARNING: model not found at ${model_src}; skipping staging (run: make download-model)." >&2
    return 0
  fi

  local local_size
  local_size="$(wc -c < "${model_src}" | tr -d ' ')"

  # run-as stat: shell user can't read app private dir; run-as can.
  local remote_size
  remote_size="$(adb -s "${ANDROID_SERIAL}" shell \
    "run-as ${APP_ID} stat -c %s 'files/${MODEL_DEST_SUBDIR}/${model_name}' 2>/dev/null || echo 0" \
    2>/dev/null | tr -d '\r' || echo 0)"
  if [[ "${remote_size}" == "${local_size}" ]]; then
    printf '%s\n' "Model already on device (${model_name}, ${local_size} bytes); skipping push."
    return 0
  fi

  printf '%s\n' "Staging ${model_name} (${local_size} bytes) → ${APP_ID}/files/${MODEL_DEST_SUBDIR}/"

  # Check available space before pushing (emulator data partitions can be small)
  local avail_kb
  avail_kb="$(adb -s "${ANDROID_SERIAL}" shell df /data 2>/dev/null \
    | awk 'NR==2{print $4}' | tr -d '\r' || echo 0)"
  local need_kb=$(( (local_size / 1024) + 65536 ))  # model + 64 MB headroom
  if [[ "${avail_kb:-0}" -lt "${need_kb}" ]] 2>/dev/null; then
    printf '%s\n' "WARNING: /data has ~${avail_kb} KiB free; need ~${need_kb} KiB for model." >&2
    printf '%s\n' "  Wipe emulator data or increase AVD storage, then retry." >&2
  fi

  # Push to world-writable temp location
  adb -s "${ANDROID_SERIAL}" push "${model_src}" "${tmp}"

  # Copy into app's private files dir via run-as (works for debug APKs on any device)
  adb -s "${ANDROID_SERIAL}" shell run-as "${APP_ID}" mkdir -p "files/${MODEL_DEST_SUBDIR}"
  adb -s "${ANDROID_SERIAL}" shell run-as "${APP_ID}" cp "${tmp}" "files/${MODEL_DEST_SUBDIR}/${model_name}"

  # Clean up temp
  adb -s "${ANDROID_SERIAL}" shell rm -f "${tmp}"

  # Verify copy completed fully — truncation happens silently when disk is full
  local staged_size
  staged_size="$(adb -s "${ANDROID_SERIAL}" shell \
    "run-as ${APP_ID} stat -c %s 'files/${MODEL_DEST_SUBDIR}/${model_name}' 2>/dev/null || echo 0" \
    2>/dev/null | tr -d '\r' || echo 0)"
  if [[ "${staged_size}" != "${local_size}" ]]; then
    printf '%s\n' "ERROR: model staging failed — staged ${staged_size} bytes, expected ${local_size}." >&2
    printf '%s\n' "  Device is likely out of space. Wipe AVD data or increase storage and retry." >&2
    return 1
  fi

  printf '%s\n' "Model staged (${local_size} bytes)."
}

install_apk_retry() {
  local apk="$1" attempt out
  for attempt in $(seq 1 10); do
    if out="$(adb -s "${ANDROID_SERIAL}" install -r "$apk" 2>&1)"; then
      printf '%s\n' "$out"
      return 0
    fi
    if [[ "$out" == *"not enough space"* || "$out" == *"Requested internal only, but not enough space"* ]]; then
      printf '%s\n' "$out" >&2
      printf '%s\n' "ERROR: emulator/device storage is full; cannot install APK." >&2
      printf '%s\n' "Free space (uninstall apps / wipe AVD data) and retry." >&2
      return 1
    fi
    if [[ "$out" == *"INSTALL_FAILED_VERSION_DOWNGRADE"* || "$out" == *"INSTALL_FAILED_UPDATE_INCOMPATIBLE"* ]]; then
      printf '%s\n' "Install requires uninstall (${APP_ID}); removing old app and retrying..." >&2
      adb -s "${ANDROID_SERIAL}" uninstall "${APP_ID}" >/dev/null 2>&1 || true
      if out="$(adb -s "${ANDROID_SERIAL}" install -r "$apk" 2>&1)"; then
        printf '%s\n' "$out"
        return 0
      fi
    fi
    printf '%s\n' "$out" >&2
    [[ "${attempt}" -eq 10 ]] && break
    sleep 1
  done
  printf '%s\n' "adb install failed after retries." >&2
  adb -s "${ANDROID_SERIAL}" install -r "$apk" || return 1
}

start_emulator_if_needed
adb wait-for-device

wait_for_android_serial 60 || {
  printf '%s\n' "No Android device in \"device\" state after wait (try: adb devices)." >&2
  exit 1
}

wait_for_boot_completed || exit 1

require_cortexkernel_maven_local() {
  local version
  version="$(grep -E '^cortexKernelVersion=' "${SAMPLE_ANDROID}/gradle.properties" | cut -d= -f2- | tr -d '[:space:]')"
  if [[ -z "${version}" ]]; then
    printf '%s\n' "cortexKernelVersion missing in ${SAMPLE_ANDROID}/gradle.properties" >&2
    exit 1
  fi
  local m2_root="${M2_REPO:-${HOME}/.m2/repository}/com/cortexswarm/cortexkernel"
  local artifact aar
  for artifact in CortexKernelCore CortexKernelMemory CortexKernelAiLiteRtLm; do
    aar="${m2_root}/${artifact}/${version}/${artifact}-${version}.aar"
    if [[ ! -f "${aar}" ]]; then
      printf '%s\n' "Missing Maven Local artifact: ${aar}" >&2
      printf '%s\n' "Publish cortexkernel-core AARs first: make platform a" >&2
      exit 1
    fi
  done
}

require_cortexkernel_maven_local

cd "${SAMPLE_ANDROID}" || exit 1
# --no-daemon: do not leave a Gradle JVM running after the build.
./gradlew ':app:assembleDebug' --no-daemon

APK="${SAMPLE_ANDROID}/app/build/outputs/apk/debug/app-debug.apk"
if [[ ! -f "$APK" ]]; then
  printf '%s\n' "Expected APK at ${APK}" >&2
  exit 1
fi

ensure_adb_target || exit 1

install_apk_retry "$APK"

stage_model

adb -s "${ANDROID_SERIAL}" shell am start -n "${MAIN_ACTIVITY}" >/dev/null

pid=""
for _ in $(seq 1 30); do
  pid="$(adb -s "${ANDROID_SERIAL}" shell pidof -s "${APP_ID}" 2>/dev/null | tr -d '\r' || true)"
  if [[ -n "${pid}" ]]; then
    break
  fi
  sleep 0.3
done

if [[ -n "${pid}" ]]; then
  exec adb -s "${ANDROID_SERIAL}" logcat --pid="${pid}" -v time
fi

printf '%s\n' "Could not resolve app PID; streaming full logcat (Ctrl+C to stop)." >&2
exec adb -s "${ANDROID_SERIAL}" logcat -v time
