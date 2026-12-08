#!/usr/bin/env bash
# Self-test for scripts/lint.sh, using stub clang-format and clang-tidy so it
# needs no real tools. Run: scripts/test-lint.sh
set -uo pipefail

root="$(cd "$(dirname "$0")/.." && pwd -P)"
lint="$root/scripts/lint.sh"
tmp="$(mktemp -d)"
trap 'rm -rf "$tmp"' EXIT

pass=0
fail=0
ok() { echo "ok   $1"; pass=$((pass + 1)); }
bad() { echo "FAIL $1"; fail=$((fail + 1)); }

cat >"$tmp/fmt" <<'STUB'
#!/usr/bin/env bash
[[ "${1:-}" == --version ]] && { echo "clang-format version 0.0.0"; exit 0; }
exit 0
STUB
cat >"$tmp/tidy" <<'STUB'
#!/usr/bin/env bash
[[ "${1:-}" == --version ]] && { echo "LLVM version 0.0.0"; exit 0; }
[[ -n "${TIDY_FAIL:-}" ]] && exit 1
exit 0
STUB
chmod +x "$tmp/fmt" "$tmp/tidy"
export CLANG_FORMAT="$tmp/fmt" CLANG_TIDY="$tmp/tidy"

db() { # <dir> <json>: write a compile database
  mkdir -p "$1"
  printf '%s' "$2" >"$1/compile_commands.json"
}

run() { "$lint" "$@" >"$tmp/out" 2>&1; echo $?; }

[[ "$(run "$tmp/none")" == 2 ]] && ok "missing database: exit 2" || bad "missing database should exit 2"

db "$tmp/empty" '[]'
[[ "$(run "$tmp/empty")" == 2 ]] && ok "empty database: exit 2" || bad "empty database should exit 2"

db "$tmp/other" '[{"file":"/elsewhere/x.cpp","directory":"/","command":"c"}]'
[[ "$(run "$tmp/other")" == 2 ]] && ok "no files under src/ test/ platforms/standalone/: exit 2" || bad "non-matching database should exit 2"

db "$tmp/real" "[{\"file\":\"$root/src/core/x.cpp\",\"directory\":\"/\",\"command\":\"c\"}]"
[[ "$(run "$tmp/real")" == 0 ]] && ok "matching database: exit 0" || bad "matching database should exit 0"
grep -q "lint ok: 1 translation units" "$tmp/out" && ok "prints the analysed count" || bad "missing the analysed count"

[[ "$(TIDY_FAIL=1 run "$tmp/real")" != 0 ]] && ok "a tidy failure fails the lint" || bad "tidy failure must fail the lint"

echo "$pass passed, $fail failed"
[[ "$fail" -eq 0 ]]
