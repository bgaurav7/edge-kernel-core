#!/usr/bin/env bash
# Self-test for scripts/bundle-ios-gemma.sh with tiny real Mach-O fixtures. Needs Xcode.
set -uo pipefail
root=$(cd "$(dirname "$0")/.." && pwd)
tool="$root/scripts/bundle-ios-gemma.sh"
if ! command -v xcrun >/dev/null 2>&1; then
  echo "NOT RUN: bundle-ios-gemma needs Xcode"
  exit 0
fi
tmp=$(mktemp -d); trap 'rm -rf "$tmp"' EXIT
fail=0
ok()  { echo "ok   $1"; }
bad() { echo "FAIL $1"; [[ -f "$tmp/out" ]] && sed 's/^/     /' "$tmp/out"; fail=1; }

old="@rpath/libGemmaModelConstraintProvider.dylib"
new="@rpath/GemmaModelConstraintProvider.framework/GemmaModelConstraintProvider"
buildpath="/Users/builder/third_party/prebuilt"

cc() { # cc <sdk> <min> <out> <install name> <extra...>
  local sdk=$1 min=$2 out=$3 name=$4 suffix="" ; shift 4
  [[ "$sdk" == iphonesimulator ]] && suffix="-simulator"
  mkdir -p "$(dirname "$out")"
  xcrun --sdk "$sdk" clang -target "arm64-apple-ios${min}${suffix}" -dynamiclib \
    -install_name "$name" -Wl,-headerpad_max_install_names -x c - -o "$out" "$@" <<<"int ${out##*/}_f(void){return 1;}" 2>/dev/null \
    || xcrun --sdk "$sdk" clang -target "arm64-apple-ios${min}${suffix}" -dynamiclib \
         -install_name "$name" -Wl,-headerpad_max_install_names -x c - -o "$out" "$@" <<<"int fixture_f(void){return 1;}"
}

make_fixture() { # make_fixture <dir>
  local d=$1 pair sdk slice pre
  for pair in "iphoneos ios-arm64 ios_arm64" "iphonesimulator ios-arm64-simulator ios_sim_arm64"; do
    read -r sdk slice pre <<<"$pair"
    local gemma="$d/prebuilt/$pre/libGemmaModelConstraintProvider.dylib"
    cc "$sdk" 26.2 "$gemma" "$old"
    cc "$sdk" 15.0 "$d/fw/EdgeKernelAI.xcframework/$slice/EdgeKernelAI.framework/EdgeKernelAI" \
      "@rpath/EdgeKernelAI.framework/EdgeKernelAI" -x none "$gemma" -Wl,-rpath,"$buildpath" -Wl,-rpath,/usr/lib/swift
    cc "$sdk" 15.0 "$d/fw/EdgeKernelMemory.xcframework/$slice/EdgeKernelMemory.framework/EdgeKernelMemory" \
      "@rpath/EdgeKernelMemory.framework/EdgeKernelMemory" -Wl,-rpath,"$buildpath"
  done
}

make_fixture "$tmp/a"
if "$tool" --frameworks "$tmp/a/fw" --prebuilt "$tmp/a/prebuilt" >"$tmp/out" 2>&1; then ok "bundles"; else bad "bundles"; fi

x="$tmp/a/fw/GemmaModelConstraintProvider.xcframework"
for slice in ios-arm64 ios-arm64-simulator; do
  g="$x/$slice/GemmaModelConstraintProvider.framework"
  [[ "$(otool -D "$g/GemmaModelConstraintProvider" 2>/dev/null | tail -1)" == "$new" ]] && ok "$slice: library install name" || bad "$slice: library install name"
  [[ "$(plutil -extract MinimumOSVersion raw "$g/Info.plist" 2>/dev/null)" == "26.2" ]] && ok "$slice: minimum OS taken from the binary" || bad "$slice: minimum OS"
  codesign --verify "$g" 2>"$tmp/out" && ok "$slice: library signature valid" || bad "$slice: library signature"

  ai="$tmp/a/fw/EdgeKernelAI.xcframework/$slice/EdgeKernelAI.framework"
  links=$(otool -L "$ai/EdgeKernelAI")
  grep -qF "$new" <<<"$links" && ok "$slice: AI links the framework" || bad "$slice: AI links the framework"
  grep -qF "$old" <<<"$links" && bad "$slice: AI still links the bare dylib" || ok "$slice: bare dylib reference gone"
  rpaths=$(otool -l "$ai/EdgeKernelAI" | awk '/LC_RPATH/{f=1} f && $1=="path"{print $2; f=0}')
  grep -q '^/Users/' <<<"$rpaths" && bad "$slice: build path left in AI" || ok "$slice: no build path in AI"
  grep -qx '/usr/lib/swift' <<<"$rpaths" && ok "$slice: system rpath kept" || bad "$slice: system rpath kept"
  grep -qx '@loader_path/..' <<<"$rpaths" && ok "$slice: AI finds sibling frameworks" || bad "$slice: sibling rpath"
  codesign --verify "$ai" 2>"$tmp/out" && ok "$slice: AI signature valid" || bad "$slice: AI signature"

  otool -l "$tmp/a/fw/EdgeKernelMemory.xcframework/$slice/EdgeKernelMemory.framework/EdgeKernelMemory" | grep -q 'path /Users/' \
    && bad "$slice: build path left in Memory" || ok "$slice: no build path in Memory"
done

"$tool" --frameworks "$tmp/a/fw" --prebuilt "$tmp/a/prebuilt" >"$tmp/out" 2>&1 && ok "second run succeeds" || bad "second run"

make_fixture "$tmp/b"
rm "$tmp/b/prebuilt/ios_arm64/libGemmaModelConstraintProvider.dylib"
"$tool" --frameworks "$tmp/b/fw" --prebuilt "$tmp/b/prebuilt" >"$tmp/out" 2>&1 && bad "missing library accepted" || ok "missing library fails"

make_fixture "$tmp/c"
rm -rf "$tmp/c/fw/EdgeKernelAI.xcframework"
"$tool" --frameworks "$tmp/c/fw" --prebuilt "$tmp/c/prebuilt" >"$tmp/out" 2>&1 && bad "missing AI framework accepted" || ok "missing AI framework fails"

exit $fail
