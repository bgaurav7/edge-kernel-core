#pragma once

// TokenBudgetEstimator — default on-device budget model arithmetic
//
// NOTE: These constants reflect the default baseline model (e.g. gemma-4-E2B-it)
// with a fixed compiled KV cache. Different backends (e.g., ONNX, llama.cpp)
// or different models will supply their own contextWindowTokens override via
// the EnginePool/ModelResourcePool. The 512 value is not universally applicable.
//
// ARCHITECTURE: The .litertlm graph has a fixed KV cache window baked into its
// compiled TensorBuffer dimensions. LiteRT-LM has no runtime bounds check on
// (current_step + new_tokens) vs kv_cache_capacity. Overflow causes:
//   Silent corruption — adjacent GPU allocation absorbs the write
//   SIGSEGV — write hits guard page (non-deterministic, depends on Metal slab
//   layout)
//
// kImageTokens = 256 — CONFIRMED EXACT from image_preprocessor_utils.cc:
//   GetAspectRatioPreservingSize(224,224,{16,16,2520,3})
//   → 224×224 upscaled to 768×768 (fills max_num_patches budget)
//   → 768/16 = 48 patches/axis → 48×48 = 2304 patches
//   → 2304 / (3×3) = 256 tokens. Constant for all 224×224 inputs.
//
// kCompiledKvWindow = 512 — INFERRED (empirical bracket):
//   ~432 tokens works, ~700 tokens crashes. 512 is the only 256-multiple in
//   range. The actual value is embedded in the flatbuffer tensor dimensions and
//   not accessible via any public engine API at runtime. Override via
//   maxHistoryTokens.
//
// Reference: CMB-007 (60-rep text + image SIGSEGV), fixed by reducing to 20
// reps.

#include <cortexkernel/core/ai/ChatMessage.h>
#include <cortexkernel/core/ai/ContentPart.h>

#include <string>
#include <vector>

namespace cortexkernel::core::ai::runtime {

namespace ai = ::cortexkernel::core::ai;
// Owner: core::ai::runtime
// Pure arithmetic estimator.
class TokenBudgetEstimator {
 public:
  // Image token cost — CONFIRMED EXACT (see file header).
  static constexpr int kImageTokens = 256;

  // Audio token cost — UNCONFIRMED estimate only.
  static constexpr int kAudioTokens = 128;

  // Chars per token: Gemma SentencePiece heuristic (4 UTF-8 chars ≈ 1 token).
  static constexpr int kCharsPerToken = 4;

  // Per-message overhead: role token + template formatting.
  static constexpr int kMessageOverhead = 2;

  // Compiled KV cache window — INFERRED (see file header).
  static constexpr int kCompiledKvWindow = 512;

  // Tokens reserved for decode phase (response tokens fed back into KV cache).
  static constexpr int kDecodeReserve = 80;

  // Safe prefill budget = compiled window − decode reserve.
  static constexpr int kSafePrefillBudget =
      kCompiledKvWindow - kDecodeReserve;  // 432

  // Estimate total prefill tokens for a full history.
  static int estimatePrefill(const std::vector<ai::ChatMessage>& history);

  // Estimate tokens for one message.
  static int estimateMessage(const ai::ChatMessage& msg);

  // Estimate tokens for a text string (ceiling division).
  static int estimateText(const std::string& text);

  // True when history exceeds budget. budget=0 uses kSafePrefillBudget.
  static bool exceedsBudget(const std::vector<ai::ChatMessage>& history,
                            int budget = 0);

  // Returns override_budget when > 0, else kSafePrefillBudget.
  static int effectiveBudget(int override_budget);

  // Priority: explicit override > (contextWindowTokens − kDecodeReserve) >
  // kSafePrefillBudget.
  static int effectiveBudget(int override_budget, int context_window_tokens);
};

}  // namespace cortexkernel::core::ai::runtime
