#!/bin/bash
set -euo pipefail

MODEL_REPO="${MODEL_REPO:-litert-community/gemma-4-E2B-it-litert-lm}"
MODEL_REF="${MODEL_REF:-main}"
MODEL_FILES="${MODEL_FILES:-gemma-4-E2B-it.litertlm}"
MODELS_ROOT="${MODELS_ROOT:-third_party/models}"
MODEL_DIR_NAME="${MODEL_DIR_NAME:-${MODEL_REPO//\//__}}"
MODEL_DIR="${MODELS_ROOT}/${MODEL_DIR_NAME}"

# gemma-4-E2B-it.litertlm is ~2.58GB on Hugging Face; partial files (~600MB) still
# parse headers but mmap fails with "Length and offset too large" and the engine
# reports TF_LITE_PREFILL_DECODE missing. Override with MIN_LITERTLM_BYTES=0 to skip.
MIN_LITERTLM_BYTES="${MIN_LITERTLM_BYTES:-2400000000}"

litertlm_meets_min_size() {
  local f="$1"
  local min="$2"
  [ -f "$f" ] || return 1
  [ "$min" -eq 0 ] && return 0
  local sz
  sz=$(wc -c <"$f" | tr -d ' ')
  [ "$sz" -ge "$min" ]
}

download_public() {
  local url="$1"
  local out="$2"
  if command -v curl >/dev/null 2>&1; then
    curl -fSL --progress-bar -o "$out" "$url"
    return
  fi
  if command -v wget >/dev/null 2>&1; then
    wget --progress=bar:force:noscroll -O "$out" "$url"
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
    curl -fSL --progress-bar -H "Authorization: Bearer ${HF_TOKEN}" -o "$out" "$url"
    return
  fi
  if command -v wget >/dev/null 2>&1; then
    wget --progress=bar:force:noscroll --header="Authorization: Bearer ${HF_TOKEN}" -O "$out" "$url"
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
    if [[ "${file}" != *.litertlm ]] || [ "${MIN_LITERTLM_BYTES}" -eq 0 ] ||
      litertlm_meets_min_size "${out}" "${MIN_LITERTLM_BYTES}"; then
      echo "==> Reusing ${out}"
      return
    fi
    local sz
    sz=$(wc -c <"${out}" | tr -d ' ')
    echo "==> Removing undersized ${out} (${sz} bytes; need >= ${MIN_LITERTLM_BYTES})."
    echo "    Truncated .litertlm files cause mmap errors and missing TF_LITE_PREFILL_DECODE."
    rm -f "${out}"
  fi
  mkdir -p "$(dirname "${out}")"
  local url="https://huggingface.co/${MODEL_REPO}/resolve/${MODEL_REF}/${file}"
  if download_public "${url}" "${out}"; then
    echo "==> Downloaded ${file} (public)"
    if [[ "${file}" == *.litertlm ]] && [ "${MIN_LITERTLM_BYTES}" -ne 0 ] &&
      ! litertlm_meets_min_size "${out}" "${MIN_LITERTLM_BYTES}"; then
      sz=$(wc -c <"${out}" | tr -d ' ')
      echo "ERROR: ${out} is ${sz} bytes after download; expected >= ${MIN_LITERTLM_BYTES}."
      exit 1
    fi
    return
  fi
  if [ -n "${HF_TOKEN:-}" ]; then
    download_with_token "${url}" "${out}"
    echo "==> Downloaded ${file} (HF_TOKEN)"
    if [[ "${file}" == *.litertlm ]] && [ "${MIN_LITERTLM_BYTES}" -ne 0 ] &&
      ! litertlm_meets_min_size "${out}" "${MIN_LITERTLM_BYTES}"; then
      sz=$(wc -c <"${out}" | tr -d ' ')
      echo "ERROR: ${out} is ${sz} bytes after download; expected >= ${MIN_LITERTLM_BYTES}."
      exit 1
    fi
    return
  fi
  echo "ERROR: failed to download ${file}."
  echo "Model may be gated; set HF_TOKEN or login with huggingface-cli."
  exit 1
}

mkdir -p "${MODEL_DIR}"

if command -v huggingface-cli >/dev/null 2>&1; then
  unset HF_HUB_DISABLE_PROGRESS_BARS
  echo "==> Downloading model repo '${MODEL_REPO}' into ${MODEL_DIR}"
  if [ -n "${MODEL_FILES}" ]; then
    # shellcheck disable=SC2206
    FILE_ARRAY=(${MODEL_FILES})
    for hf_file in "${FILE_ARRAY[@]}"; do
      hf_out="${MODEL_DIR}/${hf_file}"
      if [[ "${hf_file}" == *.litertlm ]] && [ "${MIN_LITERTLM_BYTES}" -ne 0 ] &&
        [ -f "${hf_out}" ] && ! litertlm_meets_min_size "${hf_out}" "${MIN_LITERTLM_BYTES}"; then
        sz=$(wc -c <"${hf_out}" | tr -d ' ')
        echo "==> Removing undersized ${hf_out} (${sz} bytes; need >= ${MIN_LITERTLM_BYTES})."
        rm -f "${hf_out}"
      fi
    done
    huggingface-cli download "${MODEL_REPO}" "${FILE_ARRAY[@]}" --revision "${MODEL_REF}" --local-dir "${MODEL_DIR}"
    for hf_file in "${FILE_ARRAY[@]}"; do
      hf_out="${MODEL_DIR}/${hf_file}"
      if [[ "${hf_file}" == *.litertlm ]] && [ "${MIN_LITERTLM_BYTES}" -ne 0 ] &&
        ! litertlm_meets_min_size "${hf_out}" "${MIN_LITERTLM_BYTES}"; then
        sz=$(wc -c <"${hf_out}" 2>/dev/null | tr -d ' ' || echo 0)
        echo "ERROR: ${hf_out} is ${sz} bytes; expected >= ${MIN_LITERTLM_BYTES}."
        exit 1
      fi
    done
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
