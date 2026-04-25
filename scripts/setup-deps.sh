#!/bin/bash
set -euo pipefail

LITERT_VERSION=2.1.4
LITERT_LM_VERSION=0.10.2
THIRD_PARTY_DIR="third_party"
DOWNLOAD_DIR="${THIRD_PARTY_DIR}/.downloads"
LITERT_SDK_EXTRACT_DIR="${THIRD_PARTY_DIR}/litert/litert_cc_sdk"
LITERT_LM_EXTRACT_DIR="${THIRD_PARTY_DIR}/litert_lm/LiteRT-LM-${LITERT_LM_VERSION}"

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
