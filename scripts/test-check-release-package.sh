#!/usr/bin/env bash
# Self-test for scripts/check-release-package.sh and the release-check fixtures. No network, no builds:
# the script runs with --dry-run, which prints what it would run.
set -uo pipefail
root=$(cd "$(dirname "$0")/.." && pwd)
tool="$root/scripts/check-release-package.sh"
tmp=$(mktemp -d); trap 'rm -rf "$tmp"' EXIT
fail=0
ok()  { echo "ok   $1"; }
bad() { echo "FAIL $1"; [[ -s "$tmp/out" ]] && sed 's/^/     /' "$tmp/out"; fail=1; }
check() { # check <pass|fail> <name> <command...>
  local want=$1 name=$2; shift 2
  if "$@" >"$tmp/out" 2>&1; then got=pass; else got=fail; fi
  [[ "$got" == "$want" ]] && ok "$name" || bad "$name (wanted $want, got $got)"
}
rc() { "$@" >"$tmp/out" 2>&1; echo $?; }

[[ "$(rc "$tool")" == 2 ]]                          && ok "no arguments: exit 2" || bad "no arguments should exit 2"
[[ "$(rc "$tool" 0.1 android --dry-run)" == 2 ]]    && ok "bad version: exit 2" || bad "bad version should exit 2"
[[ "$(rc "$tool" v0.1.0 android --dry-run)" == 2 ]] && ok "version with v: exit 2" || bad "version with v should exit 2"
[[ "$(rc "$tool" 0.1.0 windows --dry-run)" == 2 ]]  && ok "unknown platform: exit 2" || bad "unknown platform should exit 2"

check pass "android dry run" "$tool" 0.1.0 android --dry-run
grep -q "edgeKernelVersion=0.1.0" "$tmp/out" && ok "android: version is passed as a property" || bad "android: version property missing"
grep -q "assemble" "$tmp/out"                && ok "android: builds the fixture" || bad "android: no build command"
check pass "ios dry run" "$tool" 0.1.0 ios --dry-run
grep -q "xcodebuild\|swift build" "$tmp/out" && ok "ios: builds the fixture" || bad "ios: no build command"
grep -q "0.1.0" "$tmp/out"                   && ok "ios: version appears in the plan" || bad "ios: version missing"
check pass "both platforms by default" "$tool" 0.1.0 --dry-run
grep -qi android "$tmp/out" && grep -qi "ios" "$tmp/out" && ok "default runs android and ios" || bad "default should plan both"

a="$root/release-check/android"
[[ -d "$a" ]] && ok "android fixture exists" || bad "missing $a"
for art in edge-kernel-core edge-kernel-memory edge-kernel-ai; do
  grep -rq "io.github.bgaurav7.edgekernel:$art" "$a" && ok "android fixture depends on $art" || bad "android fixture lacks $art"
done
grep -rq "mavenCentral()" "$a" && ok "android fixture resolves from Maven Central" || bad "android fixture does not use mavenCentral()"
! grep -rqE "mavenLocal|flatDir|includeBuild|project\(\":" "$a" && ok "android fixture has no local fallback" || bad "android fixture has a local fallback"
grep -rq "edgeKernelVersion" "$a" && ok "android fixture takes its version from a property" || bad "android fixture hard-codes the version"

i="$root/release-check/ios"
[[ -d "$i" ]] && ok "ios fixture exists" || bad "missing $i"
grep -q "https://github.com/bgaurav7/edge-kernel-core" "$i/Package.swift.in" 2>/dev/null && ok "ios fixture depends by URL" || bad "ios fixture lacks the URL dependency"
grep -q '\.iOS("26\.2")' "$i/Package.swift.in" 2>/dev/null && ok "ios fixture targets iOS 26.2" || bad "ios fixture must target iOS 26.2"
grep -q "@VERSION@" "$i/Package.swift.in" 2>/dev/null && ok "ios fixture version is a placeholder" || bad "ios fixture lacks @VERSION@"
! grep -rqE 'path:|\.package\(path' "$i" && ok "ios fixture has no local path dependency" || bad "ios fixture has a local path dependency"
for p in EdgeKernelCoreKit EdgeKernelMemoryKit EdgeKernelAIKit; do
  grep -q "$p" "$i/Package.swift.in" 2>/dev/null && ok "ios fixture uses $p" || bad "ios fixture lacks $p"
done
exit $fail
