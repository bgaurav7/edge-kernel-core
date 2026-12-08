#!/usr/bin/env bash
# Build the Swift binary distribution for EdgeKernel.
#
# usage: package-swift.sh zip --frameworks DIR --out DIR
#        package-swift.sh manifest --version X.Y.Z --repo OWNER/REPO --checksums FILE --out FILE
#        package-swift.sh verify --manifest FILE --zips DIR
#
# Exits 0 on success, 1 on failure (missing input, checksum mismatch),
# and 2 on usage errors (unknown command, missing or malformed option).
set -uo pipefail

# GemmaModelConstraintProvider is Google's prebuilt library that EdgeKernelAI loads
# (see scripts/bundle-ios-gemma.sh). Each name is <name>.xcframework and binary target <name>XC.
FRAMEWORKS=(EdgeKernelCore EdgeKernelMemory EdgeKernelAI GemmaModelConstraintProvider)

usage() {
  echo "usage: package-swift.sh zip --frameworks DIR --out DIR" >&2
  echo "       package-swift.sh manifest --version X.Y.Z --repo OWNER/REPO --checksums FILE --out FILE" >&2
  echo "       package-swift.sh verify --manifest FILE --zips DIR" >&2
}

fail() {
  echo "error: $1" >&2
}

tmpdir=""
cleanup_tmpdir() {
  if [[ -n "$tmpdir" && -d "$tmpdir" ]]; then
    rm -rf "$tmpdir"
  fi
}
trap cleanup_tmpdir EXIT

checksum_for() { # <file>: print the sha256 digest of <file>
  local file="$1"
  local sum=""
  if command -v swift >/dev/null 2>&1; then
    sum="$(swift package compute-checksum "$file" 2>/dev/null || true)"
    if [[ "$sum" =~ ^[0-9a-fA-F]{64}$ ]]; then
      printf '%s\n' "$sum"
      return 0
    fi
  fi
  if command -v shasum >/dev/null 2>&1; then
    shasum -a 256 "$file" | awk '{print $1}'
  elif command -v sha256sum >/dev/null 2>&1; then
    sha256sum "$file" | awk '{print $1}'
  else
    echo "error: no sha256 tool found (need swift, shasum or sha256sum)" >&2
    return 1
  fi
}

make_tmpdir() {
  tmpdir="$(mktemp -d)" || { fail "cannot create temporary directory"; exit 1; }
}

remove_outputs() { # <dir>: delete a partial set of release files
  local m
  for m in "${FRAMEWORKS[@]}"; do rm -f "$1/${m}.xcframework.zip"; done
  rm -f "$1/checksums.txt"
}

cmd_zip() {
  local frameworks=""
  local out=""
  while (($# > 0)); do
    case "$1" in
      --frameworks)
        [[ $# -ge 2 ]] || { fail "--frameworks needs a directory argument"; usage; exit 2; }
        frameworks="$2"
        shift 2
        ;;
      --frameworks=*)
        frameworks="${1#--frameworks=}"
        shift
        ;;
      --out)
        [[ $# -ge 2 ]] || { fail "--out needs a directory argument"; usage; exit 2; }
        out="$2"
        shift 2
        ;;
      --out=*)
        out="${1#--out=}"
        shift
        ;;
      -h|--help)
        usage
        exit 0
        ;;
      --)
        shift
        if (($# > 0)); then
          fail "unexpected argument: $1"
          usage
          exit 2
        fi
        ;;
      -*)
        fail "unknown option: $1"
        usage
        exit 2
        ;;
      *)
        fail "unexpected argument: $1"
        usage
        exit 2
        ;;
    esac
  done

  [[ -n "$frameworks" ]] || { fail "missing --frameworks"; usage; exit 2; }
  [[ -n "$out" ]] || { fail "missing --out"; usage; exit 2; }

  # Every framework is required; check before creating anything.
  local m
  for m in "${FRAMEWORKS[@]}"; do
    if [[ ! -d "$frameworks/${m}.xcframework" ]]; then
      fail "missing framework: $frameworks/${m}.xcframework"
      exit 1
    fi
  done

  make_tmpdir

  local sums=""
  local sum
  for m in "${FRAMEWORKS[@]}"; do
    local name="${m}.xcframework"
    local stage="$tmpdir/stage"
    rm -rf "$stage"
    mkdir -p "$stage" || { fail "cannot create staging directory"; exit 1; }
    cp -R "$frameworks/$name" "$stage/" || { fail "cannot copy $name"; exit 1; }
    find "$stage/$name" -exec touch -t 202001010000 {} + || { fail "cannot normalize timestamps in $name"; exit 1; }
    (cd "$stage" || exit 1; find "$name" | LC_ALL=C sort | zip -X -r -q "$tmpdir/$name.zip" -@) \
      || { fail "cannot zip $name"; exit 1; }
    sum="$(checksum_for "$tmpdir/$name.zip")"
    [[ -n "$sum" ]] || { fail "cannot checksum $name.zip"; exit 1; }
    sums+="$sum  $name.zip"$'\n'
  done

  mkdir -p "$out" || { fail "cannot create output directory: $out"; exit 1; }
  for m in "${FRAMEWORKS[@]}"; do
    local name="${m}.xcframework"
    mv "$tmpdir/$name.zip" "$out/$name.zip" || {
      remove_outputs "$out"
      fail "cannot write $out/$name.zip"
      exit 1
    }
  done
  printf '%s' "$sums" > "$tmpdir/checksums.txt" || { fail "cannot write checksums"; exit 1; }
  mv "$tmpdir/checksums.txt" "$out/checksums.txt" || {
    remove_outputs "$out"
    fail "cannot write $out/checksums.txt"
    exit 1
  }
}

cmd_manifest() {
  local version=""
  local repo=""
  local checksums=""
  local out=""
  while (($# > 0)); do
    case "$1" in
      --version)
        [[ $# -ge 2 ]] || { fail "--version needs an argument"; usage; exit 2; }
        version="$2"
        shift 2
        ;;
      --version=*)
        version="${1#--version=}"
        shift
        ;;
      --repo)
        [[ $# -ge 2 ]] || { fail "--repo needs an argument"; usage; exit 2; }
        repo="$2"
        shift 2
        ;;
      --repo=*)
        repo="${1#--repo=}"
        shift
        ;;
      --checksums)
        [[ $# -ge 2 ]] || { fail "--checksums needs a file argument"; usage; exit 2; }
        checksums="$2"
        shift 2
        ;;
      --checksums=*)
        checksums="${1#--checksums=}"
        shift
        ;;
      --out)
        [[ $# -ge 2 ]] || { fail "--out needs a file argument"; usage; exit 2; }
        out="$2"
        shift 2
        ;;
      --out=*)
        out="${1#--out=}"
        shift
        ;;
      -h|--help)
        usage
        exit 0
        ;;
      --)
        shift
        if (($# > 0)); then
          fail "unexpected argument: $1"
          usage
          exit 2
        fi
        ;;
      -*)
        fail "unknown option: $1"
        usage
        exit 2
        ;;
      *)
        fail "unexpected argument: $1"
        usage
        exit 2
        ;;
    esac
  done

  [[ -n "$version" ]] || { fail "missing --version"; usage; exit 2; }
  [[ -n "$repo" ]] || { fail "missing --repo"; usage; exit 2; }
  [[ -n "$checksums" ]] || { fail "missing --checksums"; usage; exit 2; }
  [[ -n "$out" ]] || { fail "missing --out"; usage; exit 2; }

  [[ "$version" =~ ^[0-9]+\.[0-9]+\.[0-9]+$ ]] || {
    fail "invalid --version '$version': expected X.Y.Z (e.g. 0.1.0)"
    usage
    exit 2
  }
  [[ "$repo" =~ ^[A-Za-z0-9._-]+/[A-Za-z0-9._-]+$ ]] || {
    fail "invalid --repo '$repo': expected OWNER/REPO"
    usage
    exit 2
  }
  if [[ ! -f "$checksums" ]]; then
    fail "checksums file not found: $checksums"
    exit 1
  fi

  local core_sum memory_sum ai_sum gemma_sum
  core_sum="$(awk '$2 == "EdgeKernelCore.xcframework.zip" {print $1; exit}' "$checksums")"
  memory_sum="$(awk '$2 == "EdgeKernelMemory.xcframework.zip" {print $1; exit}' "$checksums")"
  ai_sum="$(awk '$2 == "EdgeKernelAI.xcframework.zip" {print $1; exit}' "$checksums")"
  gemma_sum="$(awk '$2 == "GemmaModelConstraintProvider.xcframework.zip" {print $1; exit}' "$checksums")"
  if [[ -z "$gemma_sum" ]]; then
    fail "checksums file is missing GemmaModelConstraintProvider.xcframework.zip"
    exit 1
  fi
  if [[ -z "$core_sum" ]]; then
    fail "checksums file is missing EdgeKernelCore.xcframework.zip"
    exit 1
  fi
  if [[ -z "$memory_sum" ]]; then
    fail "checksums file is missing EdgeKernelMemory.xcframework.zip"
    exit 1
  fi
  if [[ -z "$ai_sum" ]]; then
    fail "checksums file is missing EdgeKernelAI.xcframework.zip"
    exit 1
  fi

  local outdir="${out%/*}"
  if [[ "$outdir" == "$out" ]]; then
    outdir="."
  fi
  mkdir -p "$outdir" || { fail "cannot create output directory: $outdir"; exit 1; }
  local tmpfile
  tmpfile="$(mktemp "$outdir/.Package.XXXXXX.swift")" || { fail "cannot create temporary file"; exit 1; }
  if ! cat > "$tmpfile" <<EOF
// swift-tools-version: 6.0
// Generated by scripts/package-swift.sh, do not edit by hand.
import PackageDescription

let package = Package(
    name: "EdgeKernel",
    platforms: [.iOS("26.2")],
    products: [
        .library(name: "EdgeKernelCoreKit", targets: ["EdgeKernelCoreKit"]),
        .library(name: "EdgeKernelMemoryKit", targets: ["EdgeKernelMemoryKit"]),
        .library(name: "EdgeKernelAIKit", targets: ["EdgeKernelAIKit"]),
    ],
    targets: [
        .binaryTarget(
            name: "EdgeKernelCoreXC",
            url: "https://github.com/${repo}/releases/download/v${version}/EdgeKernelCore.xcframework.zip",
            checksum: "${core_sum}"
        ),
        .binaryTarget(
            name: "EdgeKernelMemoryXC",
            url: "https://github.com/${repo}/releases/download/v${version}/EdgeKernelMemory.xcframework.zip",
            checksum: "${memory_sum}"
        ),
        .binaryTarget(
            name: "EdgeKernelAIXC",
            url: "https://github.com/${repo}/releases/download/v${version}/EdgeKernelAI.xcframework.zip",
            checksum: "${ai_sum}"
        ),
        .binaryTarget(
            name: "GemmaModelConstraintProviderXC",
            url: "https://github.com/${repo}/releases/download/v${version}/GemmaModelConstraintProvider.xcframework.zip",
            checksum: "${gemma_sum}"
        ),
        .target(
            name: "EdgeKernelCoreKit",
            dependencies: ["EdgeKernelCoreXC"],
            path: "platforms/ios/EdgeKernelCore/Sources/EdgeKernelCoreKit"
        ),
        .target(
            name: "EdgeKernelMemoryKit",
            dependencies: ["EdgeKernelMemoryXC", "EdgeKernelCoreKit"],
            path: "platforms/ios/EdgeKernelMemory/Sources/EdgeKernelMemoryKit"
        ),
        .target(
            name: "EdgeKernelAIKit",
            // The Gemma library requires iOS 26.2, hence the package minimum.
            dependencies: ["EdgeKernelAIXC", "GemmaModelConstraintProviderXC", "EdgeKernelCoreKit"],
            path: "platforms/ios/EdgeKernelAI/Sources/EdgeKernelAIKit"
        ),
    ]
)
EOF
  then
    rm -f "$tmpfile"
    fail "cannot write manifest"
    exit 1
  fi
  mv "$tmpfile" "$out" || {
    rm -f "$tmpfile"
    fail "cannot write $out"
    exit 1
  }
}

parse_binary_targets() { # <manifest>: print "<name> <url> <checksum>" per binary target
  awk '
    /\.binaryTarget\(/ { inbin = 1; name = ""; url = ""; sum = "" }
    inbin && /name:[[:space:]]*"/ {
      line = $0; sub(/^[^"]*"/, "", line); sub(/".*$/, "", line); name = line
    }
    inbin && /url:[[:space:]]*"/ {
      line = $0; sub(/^[^"]*"/, "", line); sub(/".*$/, "", line); url = line
    }
    inbin && /checksum:[[:space:]]*"/ {
      line = $0; sub(/^[^"]*"/, "", line); sub(/".*$/, "", line); sum = line
    }
    inbin && /^[[:space:]]*\),?$/ {
      if (name != "") print name " " url " " sum
      inbin = 0
    }
  ' "$1"
}

cmd_verify() {
  local manifest=""
  local zips=""
  while (($# > 0)); do
    case "$1" in
      --manifest)
        [[ $# -ge 2 ]] || { fail "--manifest needs a file argument"; usage; exit 2; }
        manifest="$2"
        shift 2
        ;;
      --manifest=*)
        manifest="${1#--manifest=}"
        shift
        ;;
      --zips)
        [[ $# -ge 2 ]] || { fail "--zips needs a directory argument"; usage; exit 2; }
        zips="$2"
        shift 2
        ;;
      --zips=*)
        zips="${1#--zips=}"
        shift
        ;;
      -h|--help)
        usage
        exit 0
        ;;
      --)
        shift
        if (($# > 0)); then
          fail "unexpected argument: $1"
          usage
          exit 2
        fi
        ;;
      -*)
        fail "unknown option: $1"
        usage
        exit 2
        ;;
      *)
        fail "unexpected argument: $1"
        usage
        exit 2
        ;;
    esac
  done

  [[ -n "$manifest" ]] || { fail "missing --manifest"; usage; exit 2; }
  [[ -n "$zips" ]] || { fail "missing --zips"; usage; exit 2; }
  if [[ ! -f "$manifest" ]]; then
    fail "manifest not found: $manifest"
    exit 1
  fi

  local parsed
  parsed="$(parse_binary_targets "$manifest")"
  local status=0
  local m
  local target_count
  # Count the declarations in the text itself, not the parsed list: a one-line target must not slip past.
  target_count="$(grep -c '\.binaryTarget(' "$manifest" || true)"
  if [[ "$target_count" != "${#FRAMEWORKS[@]}" ]]; then
    echo "MISMATCH manifest declares $target_count binary targets, expected ${#FRAMEWORKS[@]}"
    status=1
  fi
  for m in "${FRAMEWORKS[@]}"; do
    local xc="${m}XC"
    local want_zip="${m}.xcframework.zip"
    local url expected
    url="$(printf '%s\n' "$parsed" | awk -v xc="$xc" '$1 == xc {print $2; exit}')"
    expected="$(printf '%s\n' "$parsed" | awk -v xc="$xc" '$1 == xc {print $3; exit}')"
    if [[ -z "$url" || -z "$expected" ]]; then
      echo "MISSING $want_zip (not declared in manifest)"
      status=1
      continue
    fi
    local zipname="${url##*/}"
    if [[ "$zipname" != "$want_zip" ]]; then
      echo "MISMATCH $xc url names $zipname, expected $want_zip"
      status=1
      continue
    fi
    if [[ ! -f "$zips/$zipname" ]]; then
      echo "MISSING $zipname"
      status=1
      continue
    fi
    local actual
    actual="$(checksum_for "$zips/$zipname")"
    if [[ "$actual" == "$expected" ]]; then
      echo "ok $zipname"
    else
      echo "MISMATCH $zipname expected $expected got $actual"
      status=1
    fi
  done
  if [[ "$status" -eq 0 ]]; then
    echo "verify ok"
  fi
  exit "$status"
}

if (($# == 0)); then
  fail "missing command"
  usage
  exit 2
fi
cmd="$1"
shift
case "$cmd" in
  zip) cmd_zip "$@" ;;
  manifest) cmd_manifest "$@" ;;
  verify) cmd_verify "$@" ;;
  -h|--help)
    usage
    exit 0
    ;;
  *)
    fail "unknown command: $cmd"
    usage
    exit 2
    ;;
esac
