#!/usr/bin/env bash
# Self-test for scripts/check-version.sh. Copies the version-bearing files into a temp tree and checks
# that a matching tag passes and every kind of mismatch fails.
set -uo pipefail
root=$(cd "$(dirname "$0")/.." && pwd)
check="$root/scripts/check-version.sh"
tmp=$(mktemp -d); trap 'rm -rf "$tmp"' EXIT
fail=0
expect() { # expect <pass|fail> <name> <command...>
  local want=$1 name=$2; shift 2
  if "$@" >"$tmp/out" 2>&1; then got=pass; else got=fail; fi
  if [[ "$got" == "$want" ]]; then echo "ok   $name"; else echo "FAIL $name (wanted $want, got $got)"; sed 's/^/     /' "$tmp/out"; fail=1; fi
}
fresh() { # fresh <version>: temp tree with every file at <version>
  rm -rf "$tmp/t"; mkdir -p "$tmp/t"
  for f in CMakeLists.txt platforms/android/gradle.properties samples/android/gradle.properties test/src/memory.cpp \
           samples/ios/EdgeKernelBench.xcodeproj/project.pbxproj scripts/set-version.py; do
    mkdir -p "$tmp/t/$(dirname "$f")"; cp "$root/$f" "$tmp/t/$f"
  done
  python3 "$tmp/t/scripts/set-version.py" "$1" >/dev/null
}

fresh 0.1.0
expect pass "tag v0.1.0 matches files at 0.1.0" "$check" --root "$tmp/t" v0.1.0
expect pass "bare 0.1.0 is accepted" "$check" --root "$tmp/t" 0.1.0
expect fail "tag v0.1.1 against files at 0.1.0" "$check" --root "$tmp/t" v0.1.1
expect fail "pre-release tag v0.1.0-rc1 is not equal to 0.1.0" "$check" --root "$tmp/t" v0.1.0-rc1
expect fail "empty tag" "$check" --root "$tmp/t" ""
expect fail "no argument" "$check" --root "$tmp/t"
expect fail "missing root" "$check" --root "$tmp/nope" v0.1.0

for f in CMakeLists.txt platforms/android/gradle.properties samples/android/gradle.properties test/src/memory.cpp \
         samples/ios/EdgeKernelBench.xcodeproj/project.pbxproj; do
  fresh 0.1.0
  python3 - "$tmp/t/$f" <<'PY'
import re, sys
p = sys.argv[1]; s = open(p).read()
s2 = s.replace("0.1.0", "0.9.9")
assert s2 != s, "no 0.1.0 literal in " + p
open(p, "w").write(s2)
PY
  expect fail "$f at 0.9.9 while the rest is 0.1.0" "$check" --root "$tmp/t" v0.1.0
done

fresh 0.1.0
rm "$tmp/t/platforms/android/gradle.properties"
expect fail "missing gradle.properties" "$check" --root "$tmp/t" v0.1.0

fresh 0.1.0
expect pass "the real tree is internally consistent (no tag)" "$check" --root "$root" --no-tag

exit $fail
