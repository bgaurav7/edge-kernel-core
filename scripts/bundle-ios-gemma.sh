#!/usr/bin/env bash
# Package Google's prebuilt Gemma constraint library as an XCFramework next to the EdgeKernel
# ones, point EdgeKernelAI at it, and remove build-machine rpaths. Run after the iOS build.
#
#   bundle-ios-gemma.sh --frameworks <XCFrameworks dir> --prebuilt <LiteRT-LM prebuilt dir>
set -euo pipefail

NAME=GemmaModelConstraintProvider
OLD_REF="@rpath/lib${NAME}.dylib"
NEW_REF="@rpath/${NAME}.framework/${NAME}"
# slice directory in an XCFramework : LiteRT-LM prebuilt directory : plist platform
SLICES=("ios-arm64:ios_arm64:iPhoneOS" "ios-arm64-simulator:ios_sim_arm64:iPhoneSimulator")

die() { echo "bundle-ios-gemma: $*" >&2; exit 1; }

frameworks="" prebuilt=""
while [[ $# -gt 0 ]]; do
  case $1 in
    --frameworks) frameworks=${2:?}; shift 2 ;;
    --prebuilt) prebuilt=${2:?}; shift 2 ;;
    *) die "unknown argument: $1" ;;
  esac
done
[[ -n "$frameworks" && -n "$prebuilt" ]] || die "usage: --frameworks DIR --prebuilt DIR"

# Check every input before changing anything.
for entry in "${SLICES[@]}"; do
  IFS=: read -r slice pre _ <<<"$entry"
  [[ -f "$prebuilt/$pre/lib${NAME}.dylib" ]] || die "missing $prebuilt/$pre/lib${NAME}.dylib"
  [[ -f "$frameworks/EdgeKernelAI.xcframework/$slice/EdgeKernelAI.framework/EdgeKernelAI" ]] \
    || die "missing EdgeKernelAI $slice in $frameworks"
done

rpaths_of() { otool -l "$1" | awk '/cmd LC_RPATH/{f=1} f && $1=="path"{print $2; f=0}'; }
minos_of()  { otool -l "$1" | awk '/cmd LC_BUILD_VERSION/{f=1} f && $1=="minos"{print $2; exit}'; }

work=$(mktemp -d); trap 'rm -rf "$work"' EXIT

wrap() { # wrap <dylib> <slice> <plist platform>
  local fw="$work/$2/$NAME.framework" minos
  mkdir -p "$fw"
  cp "$1" "$fw/$NAME"
  chmod u+w "$fw/$NAME"
  minos=$(minos_of "$fw/$NAME")
  [[ -n "$minos" ]] || die "no minimum OS version in $1"
  install_name_tool -id "$NEW_REF" "$fw/$NAME" 2>/dev/null || die "cannot rename $1"
  cat > "$fw/Info.plist" <<PLIST
<?xml version="1.0" encoding="UTF-8"?>
<!DOCTYPE plist PUBLIC "-//Apple//DTD PLIST 1.0//EN" "http://www.apple.com/DTDs/PropertyList-1.0.dtd">
<plist version="1.0">
<dict>
  <key>CFBundleExecutable</key><string>$NAME</string>
  <key>CFBundleIdentifier</key><string>io.github.bgaurav7.edgekernel.$NAME</string>
  <key>CFBundleInfoDictionaryVersion</key><string>6.0</string>
  <key>CFBundleName</key><string>$NAME</string>
  <key>CFBundlePackageType</key><string>FMWK</string>
  <key>CFBundleShortVersionString</key><string>1.0</string>
  <key>CFBundleVersion</key><string>1</string>
  <key>CFBundleSupportedPlatforms</key><array><string>$3</string></array>
  <key>MinimumOSVersion</key><string>$minos</string>
</dict>
</plist>
PLIST
  codesign --force --sign - "$fw" 2>/dev/null || die "cannot sign $fw"
}

# Drop rpaths into the build machine; let a framework find its siblings.
clean_binary() { # clean_binary <framework dir> <binary name>
  local bin="$1/$2" path
  while read -r path; do
    case $path in
      /usr/lib/*|/System/*) ;;
      /*) install_name_tool -delete_rpath "$path" "$bin" 2>/dev/null || die "cannot delete rpath $path from $bin" ;;
    esac
  done < <(rpaths_of "$bin")
  if otool -L "$bin" | grep -qF "$OLD_REF"; then
    install_name_tool -change "$OLD_REF" "$NEW_REF" "$bin" 2>/dev/null || die "cannot relink $bin"
  fi
  if ! rpaths_of "$bin" | grep -qx '@loader_path/..'; then
    install_name_tool -add_rpath '@loader_path/..' "$bin" 2>/dev/null || die "cannot add rpath to $bin"
  fi
  codesign --force --sign - "$1" 2>/dev/null || die "cannot sign $1"
}

create_args=()
for entry in "${SLICES[@]}"; do
  IFS=: read -r slice pre platform <<<"$entry"
  wrap "$prebuilt/$pre/lib${NAME}.dylib" "$slice" "$platform"
  create_args+=(-framework "$work/$slice/$NAME.framework")
done
rm -rf "${frameworks:?}/$NAME.xcframework"
xcodebuild -create-xcframework "${create_args[@]}" -output "$frameworks/$NAME.xcframework" >/dev/null

for module in EdgeKernelCore EdgeKernelMemory EdgeKernelAI; do
  for entry in "${SLICES[@]}"; do
    IFS=: read -r slice _ _ <<<"$entry"
    dir="$frameworks/$module.xcframework/$slice/$module.framework"
    if [[ -f "$dir/$module" ]]; then clean_binary "$dir" "$module"; fi
  done
done
echo "bundle-ios-gemma: wrote $frameworks/$NAME.xcframework"
