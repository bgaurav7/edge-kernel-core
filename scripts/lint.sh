#!/usr/bin/env bash
# Format check and static analysis, the same in CI and locally.
#
# usage: scripts/lint.sh <build dir with compile_commands.json>
#
# CI pins clang-format 14.0.6 and clang-tidy 23.1.4 (pip). Override the tools
# with CLANG_FORMAT and CLANG_TIDY.
set -euo pipefail

root="$(cd "$(dirname "$0")/.." && pwd -P)"
build="${1:?build directory}"
format="${CLANG_FORMAT:-clang-format}"
tidy="${CLANG_TIDY:-clang-tidy}"
db="$build/compile_commands.json"
[[ -f "$db" ]] || { echo "no $db: configure with CMAKE_EXPORT_COMPILE_COMMANDS=ON" >&2; exit 2; }
cd "$root"

echo "== format ($("$format" --version))"
find src/core src/memory src/ai test platforms/standalone/src \
  \( -name '*.cpp' -o -name '*.h' -o -name '*.hpp' \) -print0 |
  xargs -0 "$format" --dry-run --Werror

echo "== analysis ($("$tidy" --version | grep -i version | head -1))"
files="$(python3 -c '
import json, os, sys
root = sys.argv[2]
paths = {os.path.relpath(entry["file"], root) for entry in json.load(open(sys.argv[1]))}
wanted = ("src/", "test/", "platforms/standalone/")
print("\n".join(sorted(p for p in paths if p.startswith(wanted))))
' "$db" "$root")"
[[ -n "$files" ]] || {
  echo "no translation units under src/, test/ or platforms/standalone/ in $db" >&2
  exit 2
}
extra=()
if [[ "$(uname)" == Darwin ]]; then
  extra=(--extra-arg=-isysroot --extra-arg="$(xcrun --show-sdk-path)")
fi
printf '%s\n' "$files" | xargs -P "$(getconf _NPROCESSORS_ONLN)" -I{} \
  "$tidy" -p "$build" --quiet --header-filter="^$root/(src|test)/" ${extra[@]+"${extra[@]}"} {}
echo "lint ok: $(printf '%s\n' "$files" | wc -l | tr -d ' ') translation units"
