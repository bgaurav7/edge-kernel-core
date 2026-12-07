#!/usr/bin/env bash
# Publish Gluecodium to Maven Local. It is not on Maven Central, and the CMake build loads it from
# ~/.m2 while generating bindings, so run this before `make platform i` on a clean machine.
#
# Env: GLUECODIUM_DIR  use an existing checkout instead of cloning
# Extra arguments are passed to Gradle.
set -euo pipefail

ROOT="$(cd "$(dirname "${BASH_SOURCE[0]}")/.." && pwd)"
version="$(sed -n 's/^set(EDGEKERNEL_GLUECODIUM_VERSION "\([^"]*\)").*/\1/p' "$ROOT/CMakeLists.txt")"
if [[ -z "$version" ]]; then
  echo "publish-gluecodium: EDGEKERNEL_GLUECODIUM_VERSION not found in CMakeLists.txt" >&2
  exit 1
fi

dir="${GLUECODIUM_DIR:-}"
if [[ -z "$dir" ]]; then
  tmp="$(mktemp -d)"
  trap 'rm -rf "$tmp"' EXIT
  dir="$tmp/gluecodium"
  git -c advice.detachedHead=false clone --quiet --depth 1 --branch "$version" https://github.com/heremaps/gluecodium "$dir"
fi

cd "$dir"
for attempt in 1 2 3; do
  ./gradlew publishToMavenLocal "$@" && exit 0
  if [[ $attempt -lt 3 ]]; then sleep $((attempt * 60)); fi
done
exit 1
