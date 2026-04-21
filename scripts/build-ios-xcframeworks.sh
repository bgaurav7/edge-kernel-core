#!/usr/bin/env bash
# Build iOS Simulator + device .framework slices for each Gluecodium CMake target listed below,
# then create one .xcframework per target under platform/ios/XCFrameworks/.
#
# Each entry is "CMakeTarget:FrameworkBasename". FrameworkBasename must match OUTPUT_NAME on that
# target for Xcode (CortexKernel* prefix). CMakeTarget is passed to cmake --build --target.
#
# Mirror entries in platform/ios/Package.swift (xcframework paths + Swift imports).
#
# Requires: Xcode, JDK / JAVA_HOME, Gluecodium in Maven Local (see README).
set -euo pipefail

ROOT="$(cd "$(dirname "${BASH_SOURCE[0]}")/.." && pwd)"
SIM="${ROOT}/build/xcframework/sim"
DEV="${ROOT}/build/xcframework/device"
OUT_DIR="${ROOT}/platform/ios/XCFrameworks"

IOS_XCFRAMEWORK=(
  "Greeter:CortexKernelGreeter"
  "CortexKernel:CortexKernel"
  "CortexKernelConnectorsLiteRT:CortexKernelConnectorsLiteRT"
)

# Cross-compiling for iOS: CMake's default Swift try_compile can fail (host vs SDK); skip the probe.
cmake -S "$ROOT" -B "$SIM" -GXcode \
  -DCMAKE_SYSTEM_NAME=iOS \
  -DCMAKE_OSX_SYSROOT=iphonesimulator \
  -DCMAKE_OSX_ARCHITECTURES=arm64 \
  -DCMAKE_Swift_COMPILER_FORCED=ON

cmake -S "$ROOT" -B "$DEV" -GXcode \
  -DCMAKE_SYSTEM_NAME=iOS \
  -DCMAKE_OSX_SYSROOT=iphoneos \
  -DCMAKE_OSX_ARCHITECTURES=arm64 \
  -DCMAKE_Swift_COMPILER_FORCED=ON

build_args=()
for entry in "${IOS_XCFRAMEWORK[@]}"; do
  build_args+=(--target "${entry%%:*}")
done

cmake --build "$SIM" --config Release "${build_args[@]}"
cmake --build "$DEV" --config Release "${build_args[@]}"

mkdir -p "$OUT_DIR"

for entry in "${IOS_XCFRAMEWORK[@]}"; do
  cmake_target="${entry%%:*}"
  fw_name="${entry#*:}"
  FRAMEWORK_SIM="${SIM}/Release-iphonesimulator/${fw_name}.framework"
  FRAMEWORK_DEV="${DEV}/Release-iphoneos/${fw_name}.framework"
  OUT="${OUT_DIR}/${fw_name}.xcframework"

  if [[ ! -d "$FRAMEWORK_SIM" || ! -d "$FRAMEWORK_DEV" ]]; then
    echo "Missing framework for ${cmake_target} (expected ${fw_name}.framework):" >&2
    echo "  $FRAMEWORK_SIM" >&2
    echo "  $FRAMEWORK_DEV" >&2
    exit 1
  fi

  rm -rf "$OUT"
  xcodebuild -create-xcframework \
    -framework "$FRAMEWORK_SIM" \
    -framework "$FRAMEWORK_DEV" \
    -output "$OUT"
  echo "Wrote $OUT"
done
