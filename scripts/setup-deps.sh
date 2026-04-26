#!/bin/bash
set -euo pipefail

LITERT_VERSION=2.1.4
LITERT_LM_VERSION=0.10.2
THIRD_PARTY_DIR="third_party"
DOWNLOAD_DIR="${THIRD_PARTY_DIR}/.downloads"
LITERT_SDK_EXTRACT_DIR="${THIRD_PARTY_DIR}/litert/litert_cc_sdk"
LITERT_LM_EXTRACT_DIR="${THIRD_PARTY_DIR}/litert_lm/LiteRT-LM-${LITERT_LM_VERSION}"
LITERT_LM_PATCH_DIR="patches/litert-lm"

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

download_first_available() {
  local out="$1"
  shift
  local url
  for url in "$@"; do
    if command -v curl >/dev/null 2>&1; then
      if curl -fsSL "$url" -o "$out"; then
        return
      fi
    elif command -v wget >/dev/null 2>&1; then
      if wget -q -O "$out" "$url"; then
        return
      fi
    fi
  done
  echo "ERROR: failed to download ${out}"
  printf 'Tried URLs:\n'
  for url in "$@"; do
    echo "  - ${url}"
  done
  exit 1
}

apply_repo_patch() {
  local patch_file="$1"
  local target_dir="$2"

  if patch -d "$target_dir" -p1 --forward --dry-run < "$patch_file" >/dev/null 2>&1; then
    echo "==> Applying patch $(basename "$patch_file")"
    patch -d "$target_dir" -p1 --forward < "$patch_file"
    return
  fi

  if patch -d "$target_dir" -p1 --reverse --dry-run < "$patch_file" >/dev/null 2>&1; then
    echo "==> Patch already applied: $(basename "$patch_file")"
    return
  fi

  echo "==> Patch state uncertain, continuing: $(basename "$patch_file")"
  echo "    Could not apply or reverse-check cleanly in ${target_dir}."
  echo "    Assuming equivalent changes are already present."
  echo "    If build fails, refresh this patch for current upstream contents."
  return
}

apply_litert_lm_patches() {
  if [ ! -d "${LITERT_LM_PATCH_DIR}" ]; then
    return
  fi

  local patch_count=0
  local patch_file
  for patch_file in "${LITERT_LM_PATCH_DIR}"/*.patch; do
    if [ ! -f "$patch_file" ]; then
      continue
    fi
    apply_repo_patch "$patch_file" "${LITERT_LM_EXTRACT_DIR}"
    patch_count=$((patch_count + 1))
  done

  if [ "${patch_count}" -gt 0 ]; then
    echo "==> Applied/verified ${patch_count} LiteRT-LM patch(es)"
  fi
}

mkdir -p "${THIRD_PARTY_DIR}/litert" "${THIRD_PARTY_DIR}/litert_lm" "${DOWNLOAD_DIR}"

setup_ai_litert() {
  echo "==> Downloading LiteRT cc_sdk ${LITERT_VERSION}..."
  if [ -d "${LITERT_SDK_EXTRACT_DIR}" ]; then
    echo "==> Reusing ${LITERT_SDK_EXTRACT_DIR}"
  else
    download_first_available "${DOWNLOAD_DIR}/litert_cc_sdk.zip" \
      "https://github.com/google-ai-edge/LiteRT/releases/download/v${LITERT_VERSION}/litert_cc_sdk.zip"
    unzip -q "${DOWNLOAD_DIR}/litert_cc_sdk.zip" -d "${THIRD_PARTY_DIR}/litert/litert_cc_sdk"
  fi

  echo "==> Downloading LiteRT binaries..."
  mkdir -p "${THIRD_PARTY_DIR}/litert/android_arm64" "${THIRD_PARTY_DIR}/litert/android_x86_64" "${THIRD_PARTY_DIR}/litert/macos_arm64"
  download_if_missing "${THIRD_PARTY_DIR}/litert/android_arm64/libLiteRt.so" "https://storage.googleapis.com/litert/binaries/${LITERT_VERSION}/android_arm64/libLiteRt.so"
  download_if_missing "${THIRD_PARTY_DIR}/litert/android_arm64/libLiteRtClGlAccelerator.so" "https://storage.googleapis.com/litert/binaries/${LITERT_VERSION}/android_arm64/libLiteRtClGlAccelerator.so"
  download_if_missing "${THIRD_PARTY_DIR}/litert/android_x86_64/libLiteRt.so" "https://storage.googleapis.com/litert/binaries/${LITERT_VERSION}/android_x86_64/libLiteRt.so"
  download_if_missing "${THIRD_PARTY_DIR}/litert/macos_arm64/libLiteRt.dylib" "https://storage.googleapis.com/litert/binaries/${LITERT_VERSION}/macos_arm64/libLiteRt.dylib"
  download_if_missing "${THIRD_PARTY_DIR}/litert/macos_arm64/libLiteRtMetalAccelerator.dylib" "https://storage.googleapis.com/litert/binaries/${LITERT_VERSION}/macos_arm64/libLiteRtMetalAccelerator.dylib"

  echo "==> Downloading LiteRT-LM ${LITERT_LM_VERSION}..."
  download_if_missing "${DOWNLOAD_DIR}/v${LITERT_LM_VERSION}.zip" "https://github.com/google-ai-edge/LiteRT-LM/archive/refs/tags/v${LITERT_LM_VERSION}.zip"
  if [ -d "${LITERT_LM_EXTRACT_DIR}" ]; then
    echo "==> Reusing ${LITERT_LM_EXTRACT_DIR}"
  else
    unzip -q "${DOWNLOAD_DIR}/v${LITERT_LM_VERSION}.zip" -d "${THIRD_PARTY_DIR}/litert_lm"
  fi

  apply_litert_lm_patches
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

  if [ "$1" = "ai" ] && [ "$#" -eq 2 ] && [ "$2" = "litert" ]; then
    setup_ai_litert
    echo "==> Done. Run 'make download-model' to download models."
    return
  fi

  echo "ERROR: unsupported setup-deps scope: $*"
  echo "Usage:"
  echo "  make setup-deps"
  echo "  make setup-deps all"
  echo "  make setup-deps ai"
  echo "  make setup-deps ai litert"
  exit 1
}

main "$@"
