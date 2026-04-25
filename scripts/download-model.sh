#!/bin/bash
set -euo pipefail

MODEL_REPO="${MODEL_REPO:-litert-community/gemma-4-E2B-it-litert-lm}"
MODEL_REF="${MODEL_REF:-main}"
MODEL_FILES="${MODEL_FILES:-gemma-4-E2B-it.litertlm}"
MODELS_ROOT="${MODELS_ROOT:-third_party/models}"
MODEL_DIR_NAME="${MODEL_DIR_NAME:-${MODEL_REPO//\//__}}"
MODEL_DIR="${MODELS_ROOT}/${MODEL_DIR_NAME}"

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

download_single_file() {
  local file="$1"
  local out="${MODEL_DIR}/${file}"
  if [ -f "${out}" ]; then
    echo "==> Reusing ${out}"
    return
  fi
  mkdir -p "$(dirname "${out}")"
  local url="https://huggingface.co/${MODEL_REPO}/resolve/${MODEL_REF}/${file}"
  if download_public "${url}" "${out}"; then
    echo "==> Downloaded ${file} (public)"
    return
  fi
  if [ -n "${HF_TOKEN:-}" ]; then
    download_with_token "${url}" "${out}"
    echo "==> Downloaded ${file} (HF_TOKEN)"
    return
  fi
  echo "ERROR: failed to download ${file}."
  echo "Model may be gated; set HF_TOKEN or login with huggingface-cli."
  exit 1
}

mkdir -p "${MODEL_DIR}"

if command -v huggingface-cli >/dev/null 2>&1; then
  echo "==> Downloading model repo '${MODEL_REPO}' into ${MODEL_DIR}"
  if [ -n "${MODEL_FILES}" ]; then
    # shellcheck disable=SC2206
    FILE_ARRAY=(${MODEL_FILES})
    huggingface-cli download "${MODEL_REPO}" "${FILE_ARRAY[@]}" --revision "${MODEL_REF}" --local-dir "${MODEL_DIR}"
  else
    huggingface-cli download "${MODEL_REPO}" --revision "${MODEL_REF}" --local-dir "${MODEL_DIR}"
  fi
else
  if [ -z "${MODEL_FILES}" ]; then
    echo "ERROR: MODEL_FILES is required when huggingface-cli is unavailable."
    echo "Install huggingface_hub (huggingface-cli) to download a full repo snapshot."
    exit 1
  fi
  # shellcheck disable=SC2206
  FILE_ARRAY=(${MODEL_FILES})
  for model_file in "${FILE_ARRAY[@]}"; do
    download_single_file "${model_file}"
  done
fi

echo "==> Model files available at ${MODEL_DIR}"
