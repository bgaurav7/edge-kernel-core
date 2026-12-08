#!/usr/bin/env bash
# Run a published release with a real model: load, generate, cancel, close.
#
# usage: smoke-test.sh <X.Y.Z> ios <model.litertlm> [simulator name or id]
#        smoke-test.sh <X.Y.Z> android <model.litertlm> [adb serial]
set -euo pipefail

usage() { echo "usage: smoke-test.sh <X.Y.Z> ios|android <model.litertlm> [simulator or serial]" >&2; exit 2; }

(($# >= 3)) || usage
version="$1" platform="$2" model="$3"
[[ "$version" =~ ^[0-9]+\.[0-9]+\.[0-9]+$ ]] || usage
[[ "$platform" == ios || "$platform" == android ]] || usage
[[ -f "$model" ]] || { echo "error: model not found: $model" >&2; exit 1; }
model="$(cd "$(dirname "$model")" && pwd -P)/$(basename "$model")"
root="$(cd "$(dirname "$0")/.." && pwd -P)"
work="$(mktemp -d)"
trap 'rm -rf "$work"' EXIT

if [[ "$platform" == android ]]; then
  adb="$(command -v adb || echo "${ANDROID_HOME:-$HOME/Library/Android/sdk}/platform-tools/adb")"
  [[ -z "${4:-}" ]] || export ANDROID_SERIAL="$4"
  app=io.github.bgaurav7.edgekernel.releasecheck
  cp -R "$root/release-check/android" "$work/android"
  # Runs on every exit: a leftover model copy takes gigabytes on the device.
  cleanup_device() {
    "$adb" shell rm -f /data/local/tmp/smoke.litertlm >/dev/null 2>&1 || true
    "$adb" uninstall "$app.test" >/dev/null 2>&1 || true
    "$adb" uninstall "$app" >/dev/null 2>&1 || true
  }
  trap 'cleanup_device; rm -rf "$work"' EXIT
  (cd "$work/android" && ./gradlew -q -PedgeKernelVersion="$version" :app:assembleDebug :app:assembleDebugAndroidTest)
  "$adb" install -r "$work/android/app/build/outputs/apk/debug/app-debug.apk" >/dev/null
  "$adb" install -r "$work/android/app/build/outputs/apk/androidTest/debug/app-debug-androidTest.apk" >/dev/null
  "$adb" push "$model" /data/local/tmp/smoke.litertlm >/dev/null
  "$adb" shell "run-as $app sh -c 'mkdir -p files && cp /data/local/tmp/smoke.litertlm files/'"
  "$adb" shell rm /data/local/tmp/smoke.litertlm
  # am instrument exits 0 even when a test fails.
  "$adb" shell am instrument -w "$app.test/androidx.test.runner.AndroidJUnitRunner" | tee "$work/instrument.log"
  grep -q '^OK (1 test)' "$work/instrument.log" || { echo "error: smoke test failed" >&2; exit 1; }
  exit 0
fi

simulator="${4:-booted}"
if [[ "$simulator" == booted ]]; then
  simulator="$(xcrun simctl list devices booted | sed -n 's/.*(\([0-9A-F-]\{36\}\)) (Booted).*/\1/p' | head -1)"
  [[ -n "$simulator" ]] || { echo "error: no booted simulator; pass a name or id" >&2; exit 1; }
fi
destination="platform=iOS Simulator,id=$simulator"
[[ "$simulator" =~ ^[0-9A-F-]{36}$ ]] || destination="platform=iOS Simulator,name=$simulator"

cp -R "$root/release-check/ios" "$work/ios"
sed "s/@VERSION@/$version/g" "$work/ios/Package.swift.in" >"$work/ios/Package.swift"
rm "$work/ios/Package.swift.in"

cd "$work/ios"
# A simulator process reads host paths, so the model is not copied.
TEST_RUNNER_EDGEKERNEL_SMOKE_MODEL="$model" xcodebuild test -scheme ReleaseCheck \
  -destination "$destination" ARCHS=arm64 -derivedDataPath "$work/derived" 2>&1 |
  grep -E 'SMOKE|error:|✘|✔|Test run|\*\* TEST' || { echo "error: smoke test failed" >&2; exit 1; }
