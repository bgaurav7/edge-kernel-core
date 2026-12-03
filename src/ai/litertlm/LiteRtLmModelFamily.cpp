#include <edgekernel/core/ai/AiSettings.h>

#ifdef EDGEKERNEL_WITH_LITERTLM

#include <edgekernel/core/ai/ThinkingTokens.h>

#include <algorithm>
#include <cctype>
#include <string>

namespace edgekernel::litertlm {

namespace ai = ::edgekernel::core::ai;
using ai::ThinkingTokens;
namespace {

// Returns the basename of a path (everything after the last / or \).
std::string basename(const std::string& path) {
  auto pos = path.find_last_of("/\\");
  return pos == std::string::npos ? path : path.substr(pos + 1);
}

std::string toLower(std::string s) {
  std::transform(s.begin(), s.end(), s.begin(),
                 [](unsigned char c) { return std::tolower(c); });
  return s;
}

// Returns true when `haystack` contains `needle` (both lowercased by caller).
bool contains(const std::string& haystack, const std::string& needle) {
  return haystack.find(needle) != std::string::npos;
}

}  // namespace

ai::AiModelFamily detectModelFamily(const std::string& modelPath) {
  using MF = ai::AiModelFamily;
  const std::string name = toLower(basename(modelPath));

  // Match most-specific / most-recent variants first to avoid false positives
  // (e.g., "deepseek-r1" before "deepseek"; "qwen3" before "qwen2.5").

  // DeepSeek-R1 and distilled variants.
  // Require word-boundary context around "r1" to avoid false positives on
  // hypothetical names like "deepseek-r12b" or "deepseek-r10".
  if (contains(name, "deepseek")) {
    const bool hasR1 = contains(name, "-r1") || contains(name, "_r1") ||
                       contains(name, ".r1") || contains(name, "r1-") ||
                       contains(name, "r1_") || contains(name, "r1.") ||
                       contains(name, "reason");
    if (hasR1) return MF::DEEPSEEK_R1;
  }

  // SmolLM family (most specific first)
  if (contains(name, "smollm3") || contains(name, "smol-lm-3") ||
      contains(name, "smol_lm_3") || contains(name, "smollm-3")) {
    return MF::SMOLLM3;
  }
  if (contains(name, "smollm2") || contains(name, "smol-lm-2") ||
      contains(name, "smol_lm_2")) {
    return MF::SMOLLM2;
  }
  if (contains(name, "smollm") || contains(name, "smol-lm") ||
      contains(name, "smol_lm")) {
    return MF::SMOLLM2;  // treat unversioned SmolLM as SmolLM2
  }

  // Qwen family
  if (contains(name, "qwen3") || contains(name, "qwen-3") ||
      contains(name, "qwen_3")) {
    return MF::QWEN3;
  }
  if (contains(name, "qwen2.5") || contains(name, "qwen-2.5") ||
      contains(name, "qwen_2.5") || contains(name, "qwen2_5")) {
    return MF::QWEN2_5;
  }
  if (contains(name, "qwen2") || contains(name, "qwen-2") ||
      contains(name, "qwen_2")) {
    return MF::QWEN2;
  }

  // Gemma family
  if (contains(name, "gemma4") || contains(name, "gemma-4") ||
      contains(name, "gemma_4")) {
    return MF::GEMMA4;
  }
  if (contains(name, "gemma3") || contains(name, "gemma-3") ||
      contains(name, "gemma_3") || contains(name, "gemma3n") ||
      contains(name, "gemma-3n")) {
    return MF::GEMMA3;
  }
  if (contains(name, "gemma2") || contains(name, "gemma-2") ||
      contains(name, "gemma_2")) {
    return MF::GEMMA2;
  }
  if (contains(name, "gemma")) {
    return MF::GEMMA3;  // unversioned Gemma → assume Gemma 3
  }

  // Phi family
  if (contains(name, "phi-4") || contains(name, "phi4") ||
      contains(name, "phi_4")) {
    return MF::PHI4;
  }
  if (contains(name, "phi-3.5") || contains(name, "phi3.5") ||
      contains(name, "phi_3.5") || contains(name, "phi3_5")) {
    return MF::PHI3_5;
  }
  if (contains(name, "phi-3") || contains(name, "phi3") ||
      contains(name, "phi_3")) {
    return MF::PHI3;
  }

  // Llama family
  if (contains(name, "llama3") || contains(name, "llama-3") ||
      contains(name, "llama_3")) {
    return MF::LLAMA3;
  }

  // Mistral
  if (contains(name, "mistral")) {
    return MF::MISTRAL;
  }

  // Falcon
  if (contains(name, "falcon3") || contains(name, "falcon-3") ||
      contains(name, "falcon_3") || contains(name, "falcon")) {
    return MF::FALCON3;
  }

  return MF::GENERIC;
}

bool familySupportsThinking(ai::AiModelFamily family) {
  using MF = ai::AiModelFamily;
  switch (family) {
    case MF::QWEN3:
    case MF::GEMMA4:
    case MF::SMOLLM3:
    case MF::DEEPSEEK_R1:
      return true;
    default:
      return false;
  }
}

void thinkingTokens(ai::AiModelFamily family, std::string& startToken,
                    std::string& endToken) {
  using MF = ai::AiModelFamily;
  switch (family) {
    case MF::QWEN3:
      // Qwen3 chat template inserts START_XML + newline before reasoning
      // begins.
      startToken = std::string(ThinkingTokens::START_XML) + "\n";
      endToken = ThinkingTokens::END_XML;
      return;
    case MF::GEMMA4:
      startToken = ThinkingTokens::START_CHANNEL;
      endToken = ThinkingTokens::END_CHANNEL;
      return;
    case MF::SMOLLM3:
    case MF::DEEPSEEK_R1:
      startToken = ThinkingTokens::START_XML;
      endToken = ThinkingTokens::END_XML;
      return;
    default:
      startToken.clear();
      endToken.clear();
  }
}

bool familyUsesThinkingTemplateVar(ai::AiModelFamily family) {
  // Qwen3's Jinja template is gated on an `enable_thinking` context variable.
  // Setting it to "true" activates the <think> prefix in the assistant turn.
  // Other families with thinking emit think tokens unconditionally (DeepSeek,
  // SmolLM3) or don't use a Jinja template variable at all.
  return family == ai::AiModelFamily::QWEN3;
}

}  // namespace edgekernel::litertlm

#endif  // EDGEKERNEL_WITH_LITERTLM
