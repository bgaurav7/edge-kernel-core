#!/usr/bin/env bash
# Self-test for scripts/package-swift.sh with fake xcframeworks (no Xcode needed).
set -uo pipefail
root=$(cd "$(dirname "$0")/.." && pwd)
tool="$root/scripts/package-swift.sh"
tmp=$(mktemp -d); trap 'rm -rf "$tmp"' EXIT
fail=0
ok()   { echo "ok   $1"; }
bad()  { echo "FAIL $1"; [[ -f "$tmp/out" ]] && sed 's/^/     /' "$tmp/out"; fail=1; }
check() { # check <pass|fail> <name> <command...>
  local want=$1 name=$2; shift 2
  if "$@" >"$tmp/out" 2>&1; then got=pass; else got=fail; fi
  [[ "$got" == "$want" ]] && ok "$name" || bad "$name (wanted $want, got $got)"
}

fw="$tmp/fw"
gemma=GemmaModelConstraintProvider
mkdir -p "$fw/$gemma.xcframework/ios-arm64"
printf '<plist><dict/></plist>\n' > "$fw/$gemma.xcframework/Info.plist"
printf 'fake binary %s\n' "$gemma" > "$fw/$gemma.xcframework/ios-arm64/$gemma"
for m in Core Memory AI; do
  mkdir -p "$fw/EdgeKernel$m.xcframework/ios-arm64"
  printf '<plist><dict><key>Name</key><string>%s</string></dict></plist>\n' "$m" > "$fw/EdgeKernel$m.xcframework/Info.plist"
  printf 'fake binary %s\n' "$m" > "$fw/EdgeKernel$m.xcframework/ios-arm64/EdgeKernel$m"
done

out="$tmp/out-zips"
check pass "zip builds four zips and checksums.txt" "$tool" zip --frameworks "$fw" --out "$out"
for m in Core Memory AI; do
  z="$out/EdgeKernel$m.xcframework.zip"
  [[ -f "$z" ]] && ok "zip exists: EdgeKernel$m.xcframework.zip" || bad "missing $z"
  want=$(shasum -a 256 "$z" 2>/dev/null | awk '{print $1}')
  got=$(grep "EdgeKernel$m.xcframework.zip" "$out/checksums.txt" 2>/dev/null | awk '{print $1}')
  [[ -n "$want" && "$want" == "$got" ]] && ok "checksum recorded for $m" || bad "checksum for $m (want '$want', got '$got')"
  # the xcframework directory must sit at the zip root
  listing=$(unzip -l "$z" 2>/dev/null); grep -q " EdgeKernel$m.xcframework/Info.plist" <<<"$listing" && ok "layout: $m xcframework at zip root" || bad "layout of $z"
done
if command -v swift >/dev/null; then
  want=$(swift package compute-checksum "$out/EdgeKernelCore.xcframework.zip" 2>/dev/null)
  got=$(grep "EdgeKernelCore.xcframework.zip" "$out/checksums.txt" | awk '{print $1}')
  [[ -n "$want" && "$want" == "$got" ]] && ok "checksum equals swift package compute-checksum" || bad "swift checksum (want '$want', got '$got')"
fi

# zip is reproducible: same input, same bytes
check pass "zip again into a second folder" "$tool" zip --frameworks "$fw" --out "$tmp/out-zips2"
cmp -s "$out/EdgeKernelCore.xcframework.zip" "$tmp/out-zips2/EdgeKernelCore.xcframework.zip" && ok "zip output is reproducible" || bad "zip output differs between runs"

check fail "zip with a missing framework fails" "$tool" zip --frameworks "$tmp/empty" --out "$tmp/o3"
check fail "unknown command fails" "$tool" nope

man="$tmp/Package.swift"
check pass "manifest generates" "$tool" manifest --version 0.1.0 --repo bgaurav7/edge-kernel-core --checksums "$out/checksums.txt" --out "$man"
for m in Core Memory AI; do
  c=$(grep "EdgeKernel$m.xcframework.zip" "$out/checksums.txt" | awk '{print $1}')
  grep -q "https://github.com/bgaurav7/edge-kernel-core/releases/download/v0.1.0/EdgeKernel$m.xcframework.zip" "$man" && ok "manifest url for $m" || bad "manifest url for $m"
  grep -q "$c" "$man" && ok "manifest checksum for $m" || bad "manifest checksum for $m"
done
for p in EdgeKernelCoreKit EdgeKernelMemoryKit EdgeKernelAIKit; do grep -q "\"$p\"" "$man" && ok "product $p" || bad "product $p"; done
grep -q 'path: "platforms/ios/EdgeKernelCore/Sources/EdgeKernelCoreKit"' "$man" && ok "Kit sources path" || bad "Kit sources path"
# EdgeKernelAI.framework loads the Gemma constraint library, so the AI product must ship it.
grep -q "releases/download/v0.1.0/$gemma.xcframework.zip" "$man" && ok "manifest url for $gemma" || bad "manifest url for $gemma"
grep -A2 'name: "EdgeKernelAIKit",' "$man" | grep -q "\"${gemma}XC\"" && ok "AI depends on the Gemma library" || bad "AI depends on the Gemma library"
# EdgeKernelMemory.framework links EdgeKernelCore, so the Memory product must bring Core with it.
grep -A2 'name: "EdgeKernelMemoryKit",' "$man" | grep -q '"EdgeKernelCoreKit"' && ok "Memory depends on Core" || bad "Memory depends on Core"
grep -q '\.iOS("26\.2")' "$man" && ok "package requires iOS 26.2" || bad "package requires iOS 26.2"
if command -v swift >/dev/null; then
  mkdir -p "$tmp/pkg/platforms/ios"; cp -R "$root/platforms/ios/EdgeKernelCore" "$root/platforms/ios/EdgeKernelMemory" "$root/platforms/ios/EdgeKernelAI" "$tmp/pkg/platforms/ios/"
  cp "$man" "$tmp/pkg/Package.swift"
  ( cd "$tmp/pkg" && swift package dump-package >"$tmp/dump.json" 2>"$tmp/out" ) && ok "swift parses the manifest" || bad "swift parse of the manifest"
fi
check fail "manifest with a bad version fails" "$tool" manifest --version 0.1 --repo bgaurav7/edge-kernel-core --checksums "$out/checksums.txt" --out "$tmp/x.swift"
check fail "manifest with a missing checksum fails" "$tool" manifest --version 0.1.0 --repo bgaurav7/edge-kernel-core --checksums /dev/null --out "$tmp/y.swift"

check pass "verify passes on untouched zips" "$tool" verify --manifest "$man" --zips "$out"
cp -R "$out" "$tmp/tampered"; printf 'x' >> "$tmp/tampered/EdgeKernelAI.xcframework.zip"
check fail "verify fails on a tampered zip" "$tool" verify --manifest "$man" --zips "$tmp/tampered"
rm "$tmp/tampered/EdgeKernelMemory.xcframework.zip"
check fail "verify fails on a missing zip" "$tool" verify --manifest "$man" --zips "$tmp/tampered"

# a manifest with an extra binary target must not verify
extra="$tmp/extra.swift"
sed 's|^    targets: \[|    targets: [\n        .binaryTarget(name: "Evil", url: "https://example.com/Evil.xcframework.zip", checksum: "00"),|' "$man" > "$extra"
grep -q Evil "$extra" && ok "extra-target fixture built" || bad "extra-target fixture"
check fail "verify rejects an extra binary target" "$tool" verify --manifest "$extra" --zips "$out"
# a manifest whose url names a non-canonical zip must not verify
odd="$tmp/odd.swift"
sed 's|EdgeKernelAI.xcframework.zip"|Other.zip"|' "$man" > "$odd"
cp "$out/EdgeKernelAI.xcframework.zip" "$tmp/Other.zip"; cp -R "$out" "$tmp/odd-zips"; cp "$tmp/Other.zip" "$tmp/odd-zips/Other.zip"
check fail "verify rejects a non-canonical zip name" "$tool" verify --manifest "$odd" --zips "$tmp/odd-zips"
exit $fail
