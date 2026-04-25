#!/bin/bash
set -euo pipefail

MODEL_REPO="litert-community/gemma-4-E2B-it-litert-lm"
MODEL_FILE="gemma-4-E2B-it.litertlm"
MODEL_DIR="third_party/models"

mkdir -p "${MODEL_DIR}"

if [ -f "${MODEL_DIR}/${MODEL_FILE}" ]; then
  echo "==> Reusing existing model at ${MODEL_DIR}/${MODEL_FILE}"
  exit 0
fi

download_with_token() {
  local url="$1"
  local out="$2"
  if command -v curl >/dev/null 2>&1; then
    curl -fsSL -H "Authorization: Bearer ${HF_TOKEN}" "$url" -o "$out"
    return
  fi
  if command -v wget >/dev/null 2>&1; then
    wget -q --header="Authorization: Bearer ${HF_TOKEN}" "$url" -O "$out"
    return
  fi
  echo "ERROR: neither curl nor wget is installed."
  echo "Install curl (recommended) or wget, then retry."
  exit 1
}

download_public() {
  local url="$1"
  local out="$2"
  if command -v curl >/dev/null 2>&1; then
    curl -fsSL "$url" -o "$out"
    return
  fi
  if command -v wget >/dev/null 2>&1; then
    wget -q "$url" -O "$out"
    return
  fi
  echo "ERROR: neither curl nor wget is installed."
  echo "Install curl (recommended) or wget, then retry."
  exit 1
}

echo "==> Downloading ${MODEL_FILE} from HuggingFace..."
if command -v huggingface-cli &>/dev/null; then
  huggingface-cli download "${MODEL_REPO}" "${MODEL_FILE}" --local-dir "${MODEL_DIR}"
else
  MODEL_URL="https://huggingface.co/${MODEL_REPO}/resolve/main/${MODEL_FILE}"
  if download_public "${MODEL_URL}" "${MODEL_DIR}/${MODEL_FILE}"; then
    echo "==> Downloaded without authentication."
  elif [ -n "${HF_TOKEN:-}" ]; then
    download_with_token "${MODEL_URL}" "${MODEL_DIR}/${MODEL_FILE}"
    echo "==> Downloaded with HF_TOKEN authentication."
  else
    echo "ERROR: public download failed and HF_TOKEN is not set."
    echo "If this model becomes gated, either:"
    echo "  - pip install huggingface_hub && huggingface-cli login"
    echo "  - export HF_TOKEN=<your_token> and retry"
    exit 1
  fi
fi

echo "==> Model saved to ${MODEL_DIR}/${MODEL_FILE}"
