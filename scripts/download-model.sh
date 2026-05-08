#!/bin/bash
set -euo pipefail

# MODEL_ID lookup — sets MODEL_REPO, MODEL_FILES, and MIN_LITERTLM_BYTES.
# Usage: MODEL_ID=phi-4-mini bash scripts/download-model.sh
# Supported IDs: gemma-4-e2b, gemma-4-e4b, gemma-3n-e2b, gemma-3n-e4b, gemma-3-1b,
#   gemma-3-270m, functiongemma, phi-4-mini, qwen3-0.6b, qwen2.5-0.5b, qwen2.5-1.5b,
#   deepseek-r1-1.5b, tinyllama-1.1b, smollm-135m, fastvlm-0.5b
MODEL_ID="${MODEL_ID:-}"
if [ -n "$MODEL_ID" ]; then
  case "$MODEL_ID" in
    gemma-4-e2b)      MODEL_REPO="litert-community/gemma-4-E2B-it-litert-lm";       MODEL_FILES="gemma-4-E2B-it.litertlm";                                          MIN_LITERTLM_BYTES=2400000000 ;;
    gemma-4-e4b)      MODEL_REPO="litert-community/gemma-4-E4B-it-litert-lm";       MODEL_FILES="gemma-4-E4B-it.litertlm";                                          MIN_LITERTLM_BYTES=3400000000 ;;
    gemma-3n-e2b)     MODEL_REPO="google/gemma-3n-E2B-it-litert-lm";                MODEL_FILES="gemma-3n-E2B-it.litertlm";                                         MIN_LITERTLM_BYTES=2300000000 ;;
    gemma-3n-e4b)     MODEL_REPO="google/gemma-3n-E4B-it-litert-lm";                MODEL_FILES="gemma-3n-E4B-it.litertlm";                                         MIN_LITERTLM_BYTES=3700000000 ;;
    gemma-3-1b)       MODEL_REPO="litert-community/Gemma3-1B-IT";                   MODEL_FILES="Gemma3-1B-IT_multi-prefill-seq_q4_ekv4096.litertlm";               MIN_LITERTLM_BYTES=800000000  ;;
    gemma-3-270m)     MODEL_REPO="litert-community/gemma-3-270m-it";                MODEL_FILES="gemma3-270m-it-q8.litertlm";                                       MIN_LITERTLM_BYTES=200000000  ;;
    functiongemma)    MODEL_REPO="litert-community/FunctionGemma";                  MODEL_FILES="functiongemma-mobile-actions_q8_ekv1024.litertlm";                 MIN_LITERTLM_BYTES=250000000  ;;
    phi-4-mini)       MODEL_REPO="litert-community/Phi-4-mini-instruct";            MODEL_FILES="Phi-4-mini-instruct_multi-prefill-seq_q8_ekv4096.litertlm";        MIN_LITERTLM_BYTES=3500000000 ;;
    qwen3-0.6b)       MODEL_REPO="litert-community/Qwen3-0.6B";                     MODEL_FILES="Qwen3-0.6B.litertlm";                                              MIN_LITERTLM_BYTES=400000000  ;;
    qwen2.5-0.5b)     MODEL_REPO="litert-community/Qwen2.5-0.5B-Instruct";         MODEL_FILES="Qwen2.5-0.5B-Instruct.litertlm";                                   MIN_LITERTLM_BYTES=300000000  ;;
    qwen2.5-1.5b)     MODEL_REPO="litert-community/Qwen2.5-1.5B-Instruct";         MODEL_FILES="Qwen2.5-1.5B-Instruct_multi-prefill-seq_q8_ekv4096.litertlm";      MIN_LITERTLM_BYTES=1000000000 ;;
    deepseek-r1-1.5b) MODEL_REPO="litert-community/DeepSeek-R1-Distill-Qwen-1.5B"; MODEL_FILES="DeepSeek-R1-Distill-Qwen-1.5B_multi-prefill-seq_q8_ekv4096.litertlm"; MIN_LITERTLM_BYTES=1000000000 ;;
    tinyllama-1.1b)   MODEL_REPO="litert-community/TinyLlama-1.1B-Chat-v1.0";      MODEL_FILES="TinyLlama-1.1B-Chat-v1.0.litertlm";                                MIN_LITERTLM_BYTES=800000000  ;;
    smollm-135m)      MODEL_REPO="litert-community/SmolLM-135M-Instruct";           MODEL_FILES="SmolLM-135M-Instruct.litertlm";                                    MIN_LITERTLM_BYTES=80000000   ;;
    fastvlm-0.5b)     MODEL_REPO="litert-community/FastVLM-0.5B";                  MODEL_FILES="FastVLM-0.5B.litertlm";                                            MIN_LITERTLM_BYTES=300000000  ;;
    *) echo "ERROR: unknown MODEL_ID '${MODEL_ID}'."; echo "Supported: gemma-4-e2b, gemma-4-e4b, gemma-3n-e2b, gemma-3n-e4b, gemma-3-1b, gemma-3-270m, functiongemma, phi-4-mini, qwen3-0.6b, qwen2.5-0.5b, qwen2.5-1.5b, deepseek-r1-1.5b, tinyllama-1.1b, smollm-135m, fastvlm-0.5b"; exit 1 ;;
  esac
fi

if [ -z "${MODEL_REPO:-}" ]; then
  echo "ERROR: MODEL_ID must be set. e.g. MODEL_ID=gemma-4-e2b"
  echo "Supported: gemma-4-e2b, gemma-4-e4b, gemma-3n-e2b, gemma-3n-e4b, gemma-3-1b, gemma-3-270m, functiongemma, phi-4-mini, qwen3-0.6b, qwen2.5-0.5b, qwen2.5-1.5b, deepseek-r1-1.5b, tinyllama-1.1b, smollm-135m, fastvlm-0.5b"
  exit 1
fi
MODEL_REF="${MODEL_REF:-main}"
MODELS_ROOT="${MODELS_ROOT:-third_party/models}"
MODEL_DIR="${MODELS_ROOT}/${MODEL_ID}"

# Minimum file size check — rejects truncated downloads. Set by the MODEL_ID lookup above.
# Override with MIN_LITERTLM_BYTES=0 to skip the check.
MIN_LITERTLM_BYTES="${MIN_LITERTLM_BYTES:-0}"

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
