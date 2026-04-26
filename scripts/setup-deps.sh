#!/bin/bash
set -euo pipefail

LITERT_LM_VERSION=0.10.2
LITERT_LM_ZIP_SHA256="070057a9805fc15485628f56808eff0b0da618563c5985a96b234c98ac27f3c8"
LITERT_CC_SDK_VERSION=v2.1.4
LITERT_CC_SDK_SHA256="7bbacd6cd119742267125656a3d0b2b9a23e501608e35856e0171968b6b0b507"
THIRD_PARTY_DIR="third_party"
DOWNLOAD_DIR="${THIRD_PARTY_DIR}/.downloads"
LITERT_LM_EXTRACT_DIR="${THIRD_PARTY_DIR}/litert_lm/LiteRT-LM-${LITERT_LM_VERSION}"
LITERT_CC_SDK_DIR="${THIRD_PARTY_DIR}/litert_cc_sdk"
LITERT_CC_SDK_STAMP="${LITERT_CC_SDK_DIR}/.cortexkernel-extract-stamp"

download_file() {
  local url="$1"
  local out="$2"
  if command -v curl >/dev/null 2>&1; then
    curl -fsSL "$url" -o "$out"
    return
  fi
  if command -v wget >/dev/null 2>&1; then
    wget -q -O "$out" "$url"
    return
  fi
  echo "ERROR: neither curl nor wget is installed."
  echo "Install curl (recommended) or wget, then retry."
  exit 1
}

download_if_missing() {
  local out="$1"
  shift
  if [ -f "$out" ]; then
    echo "==> Reusing ${out}"
    return
  fi
  download_file "$1" "$out"
}

verify_sha256() {
  local file_path="$1"
  local expected_sha="$2"
  local actual_sha

  if command -v shasum >/dev/null 2>&1; then
    actual_sha="$(shasum -a 256 "$file_path" | awk '{print $1}')"
  elif command -v sha256sum >/dev/null 2>&1; then
    actual_sha="$(sha256sum "$file_path" | awk '{print $1}')"
  else
    echo "ERROR: neither shasum nor sha256sum is installed."
    exit 1
  fi

  if [ "$actual_sha" != "$expected_sha" ]; then
    echo "ERROR: checksum mismatch for ${file_path}"
    echo "Expected: ${expected_sha}"
    echo "Actual:   ${actual_sha}"
    exit 1
  fi
}

maybe_git_lfs_pull() {
  local repo_dir="$1"
  if [ ! -d "${repo_dir}/.git" ]; then
    return
  fi
  if ! command -v git >/dev/null 2>&1; then
    return
  fi
  if ! command -v git-lfs >/dev/null 2>&1; then
    return
  fi
  echo "==> Running git lfs pull in ${repo_dir}"
  (cd "$repo_dir" && git lfs pull)
}

mkdir -p "${THIRD_PARTY_DIR}/litert_lm" "${DOWNLOAD_DIR}"

setup_litert_cc_sdk_headers() {
  # Release zip is cached next to other third-party archives (e.g. v0.10.2.zip).
  mkdir -p "${DOWNLOAD_DIR}"
  local zip_path="${DOWNLOAD_DIR}/litert_cc_sdk_${LITERT_CC_SDK_VERSION}.zip"
  download_if_missing "$zip_path" \
    "https://github.com/google-ai-edge/LiteRT/releases/download/${LITERT_CC_SDK_VERSION}/litert_cc_sdk.zip"
  verify_sha256 "$zip_path" "${LITERT_CC_SDK_SHA256}"

  if [ -f "${LITERT_CC_SDK_STAMP}" ] &&
    [ "$(tr -d '\r\n' <"${LITERT_CC_SDK_STAMP}")" = "litert_cc_sdk ${LITERT_CC_SDK_VERSION}" ]; then
    echo "==> Reusing ${LITERT_CC_SDK_DIR} (same ${LITERT_CC_SDK_VERSION})"
    return
  fi

  rm -rf "${LITERT_CC_SDK_DIR}"
  unzip -q "$zip_path" -d "${LITERT_CC_SDK_DIR}"
  find "${LITERT_CC_SDK_DIR}" \
    \( -name "*.so" -o -name "*.a" -o -name "*.dylib" \) -delete
  printf 'litert_cc_sdk %s\n' "${LITERT_CC_SDK_VERSION}" >"${LITERT_CC_SDK_STAMP}"
}

setup_ai_litert() {
  echo "==> Downloading LiteRT cc SDK headers (${LITERT_CC_SDK_VERSION})..."
  setup_litert_cc_sdk_headers
  echo "==> Downloading LiteRT-LM ${LITERT_LM_VERSION}..."
  download_if_missing "${DOWNLOAD_DIR}/v${LITERT_LM_VERSION}.zip" "https://github.com/google-ai-edge/LiteRT-LM/archive/refs/tags/v${LITERT_LM_VERSION}.zip"
  verify_sha256 "${DOWNLOAD_DIR}/v${LITERT_LM_VERSION}.zip" "${LITERT_LM_ZIP_SHA256}"

  if [ -f "${LITERT_LM_EXTRACT_DIR}/WORKSPACE" ]; then
    echo "==> Reusing ${LITERT_LM_EXTRACT_DIR}"
    maybe_git_lfs_pull "${LITERT_LM_EXTRACT_DIR}"
    return
  fi

  rm -rf "${LITERT_LM_EXTRACT_DIR}"
  unzip -q "${DOWNLOAD_DIR}/v${LITERT_LM_VERSION}.zip" -d "${THIRD_PARTY_DIR}/litert_lm"
  maybe_git_lfs_pull "${LITERT_LM_EXTRACT_DIR}"
}

main() {
  if [ "$#" -eq 0 ] || [ "$1" = "all" ]; then
    setup_ai_litert
    echo "==> Done. Run 'make download-model' to download models."
    return
  fi

  if [ "$1" = "ai" ] && [ "$#" -eq 1 ]; then
    setup_ai_litert
    echo "==> Done. Run 'make download-model' to download models."
    return
  fi

  if [ "$1" = "ai" ] && [ "$#" -eq 2 ] && { [ "$2" = "litert" ] || [ "$2" = "litertlm" ]; }; then
    setup_ai_litert
    echo "==> Done. Run 'make download-model' to download models."
    return
  fi

  echo "ERROR: unsupported setup-deps scope: $*"
  echo "Usage:"
  echo "  make setup-deps"
  echo "  make setup-deps all"
  echo "  make setup-deps ai"
  echo "  make setup-deps ai litertlm"
  echo "  (alias: make setup-deps ai litert)"
  exit 1
}

main "$@"
