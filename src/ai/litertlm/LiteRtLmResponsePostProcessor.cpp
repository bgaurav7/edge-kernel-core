#include "LiteRtLmResponsePostProcessor.h"

#ifdef EDGEKERNEL_WITH_LITERTLM

#include <edgekernel/core/ai/ThinkingTokens.h>
#include <edgekernel/core/ai/ToolCallTokens.h>

#include <cstring>

#include "LiteRtLmWire.h"

namespace edgekernel::litertlm {

namespace ai = ::edgekernel::core::ai;
using ai::ThinkingTokens;
using ai::ToolCallTokens;

// ── Utility
// ───────────────────────────────────────────────────────────────────

std::string LiteRtLmResponsePostProcessor::trimLeadingNewline(
    const std::string& text) {
  if (!text.empty() && text[0] == '\n') return text.substr(1);
  return text;
}

// ── Thinking block helpers
// ────────────────────────────────────────────────────

ProcessedResponse LiteRtLmResponsePostProcessor::extractThinkBlock_Gemma4(
    const std::string& text) {
  // Gemma 4 routes reasoning via the "thought" channel using these token
  // boundaries.
  const std::string& kOpen = ThinkingTokens::START_CHANNEL;
  const std::string& kClose = ThinkingTokens::END_CHANNEL;

  ProcessedResponse out;
  const auto startPos = text.find(kOpen);
  if (startPos == std::string::npos) {
    out.answer = text;
    return out;
  }

  out.answer = text.substr(0, startPos);

  const auto contentStart = startPos + kOpen.size();
  const auto endPos = text.find(kClose, contentStart);
  if (endPos == std::string::npos) {
    out.thinking_content = text.substr(contentStart);
    return out;
  }

  out.thinking_content = text.substr(contentStart, endPos - contentStart);
  out.answer += trimLeadingNewline(text.substr(endPos + kClose.size()));
  return out;
}

ProcessedResponse LiteRtLmResponsePostProcessor::extractThinkBlock_Standard(
    const std::string& text, const std::string& start, const std::string& end) {
  ProcessedResponse out;

  const auto startPos = text.find(start);
  if (startPos == std::string::npos) {
    out.answer = text;
    return out;
  }

  out.answer = text.substr(0, startPos);

  const auto contentStart = startPos + start.size();
  const auto endPos = text.find(end, contentStart);
  if (endPos == std::string::npos) {
    out.thinking_content = text.substr(contentStart);
    return out;
  }

  out.thinking_content = text.substr(contentStart, endPos - contentStart);
  out.answer += trimLeadingNewline(text.substr(endPos + end.size()));
  return out;
}

// ── Turn delimiter helpers (Mode B only) ─────────────────────────────────────

std::string LiteRtLmResponsePostProcessor::stripTurnDelimiters_Gemma(
    const std::string& text) {
  const char* kPrefix = kTurnPrefixGemmaModel;
  const char* kSuffix = kTurnSuffixGemma;
  const std::size_t prefixLen = std::strlen(kPrefix);
  const std::size_t suffixLen = std::strlen(kSuffix);

  std::string result = text;

  if (result.size() >= prefixLen &&
      result.compare(0, prefixLen, kPrefix) == 0) {
    result = result.substr(prefixLen);
  }

  if (result.size() >= suffixLen &&
      result.compare(result.size() - suffixLen, suffixLen, kSuffix) == 0) {
    result.resize(result.size() - suffixLen);
  }

  return result;
}

std::string LiteRtLmResponsePostProcessor::stripTurnDelimiters_QwenStyle(
    const std::string& text) {
  const char* kPrefix = kTurnPrefixImStartAssistant;
  const char* kSuffix = kTurnSuffixImEnd;
  const std::size_t prefixLen = std::strlen(kPrefix);
  const std::size_t suffixLen = std::strlen(kSuffix);

  std::string result = text;

  if (result.size() >= prefixLen &&
      result.compare(0, prefixLen, kPrefix) == 0) {
    result = result.substr(prefixLen);
  }

  if (result.size() >= suffixLen &&
      result.compare(result.size() - suffixLen, suffixLen, kSuffix) == 0) {
    result.resize(result.size() - suffixLen);
  }

  return result;
}

// ── Tool call helpers (Mode B only) ──────────────────────────────────────────

std::string LiteRtLmResponsePostProcessor::extractToolCall_Gemma4(
    const std::string& text) {
  const std::string& kOpen = ToolCallTokens::START_PIPE;
  const std::string& kClose = ToolCallTokens::START_PIPE_ALT;

  const auto startPos = text.find(kOpen);
  if (startPos == std::string::npos) return {};

  const auto contentStart = startPos + kOpen.size();
  const auto endPos = text.find(kClose, contentStart);
  if (endPos == std::string::npos) return text.substr(contentStart);
  return text.substr(contentStart, endPos - contentStart);
}

std::string LiteRtLmResponsePostProcessor::extractToolCall_FunctionGemma(
    const std::string& text) {
  const std::string& kOpen = ToolCallTokens::START_BRACKET;
  const std::string& kClose = ToolCallTokens::END_BRACKET;

  const auto startPos = text.find(kOpen);
  if (startPos == std::string::npos) return {};

  const auto contentStart = startPos + kOpen.size();
  const auto endPos = text.find(kClose, contentStart);
  if (endPos == std::string::npos) return text.substr(contentStart);
  return text.substr(contentStart, endPos - contentStart);
}

std::string LiteRtLmResponsePostProcessor::extractToolCall_HermesXml(
    const std::string& text) {
  const std::string& kOpen = ToolCallTokens::START_XML;
  const std::string& kClose = ToolCallTokens::END_XML;

  const auto startPos = text.find(kOpen);
  if (startPos == std::string::npos) return {};

  const auto contentStart = startPos + kOpen.size();
  const auto endPos = text.find(kClose, contentStart);
  if (endPos == std::string::npos) return text.substr(contentStart);
  return text.substr(contentStart, endPos - contentStart);
}

// ── Primary entry points
// ──────────────────────────────────────────────────────

ProcessedResponse LiteRtLmResponsePostProcessor::process(
    const std::string& raw_text, ai::AiModelFamily family) {
  using MF = ai::AiModelFamily;
  switch (family) {
    case MF::GEMMA4:
      return extractThinkBlock_Gemma4(raw_text);

    case MF::DEEPSEEK_R1:
      return extractThinkBlock_Standard(raw_text, ThinkingTokens::START_XML,
                                        ThinkingTokens::END_XML);

    case MF::QWEN3:
      return extractThinkBlock_Standard(raw_text, ThinkingTokens::START_XML,
                                        ThinkingTokens::END_XML);

    case MF::SMOLLM3:
      return extractThinkBlock_Standard(raw_text, ThinkingTokens::START_XML,
                                        ThinkingTokens::END_XML);

    default: {
      ProcessedResponse out;
      out.answer = raw_text;
      return out;
    }
  }
}

ProcessedResponse LiteRtLmResponsePostProcessor::processRaw(
    const std::string& raw_text, ai::AiModelFamily family) {
  using MF = ai::AiModelFamily;

  // Step 1: Strip turn delimiters
  std::string text = raw_text;
  bool hadDelimiters = false;
  switch (family) {
    case MF::GEMMA2:
    case MF::GEMMA3:
    case MF::GEMMA4: {
      std::string stripped = stripTurnDelimiters_Gemma(text);
      hadDelimiters = (stripped != text);
      text = std::move(stripped);
      break;
    }
    case MF::QWEN2:
    case MF::QWEN2_5:
    case MF::QWEN3:
    case MF::PHI3:
    case MF::PHI3_5:
    case MF::PHI4:
    case MF::DEEPSEEK_R1: {
      std::string stripped = stripTurnDelimiters_QwenStyle(text);
      hadDelimiters = (stripped != text);
      text = std::move(stripped);
      break;
    }
    default:
      break;
  }

  // Step 2: Extract thinking block (reuse Mode A logic)
  ProcessedResponse out = process(text, family);
  out.had_turn_delimiters = hadDelimiters;

  // Step 3: Extract tool call from cleaned answer text.
  // Tool call scan runs AFTER thinking is stripped so tokens embedded inside
  // reasoning don't match as real tool calls (critical for Qwen3/SmolLM3).
  switch (family) {
    case MF::GEMMA4:
      out.tool_call_raw = extractToolCall_Gemma4(out.answer);
      break;
    case MF::GEMMA3:
      out.tool_call_raw = extractToolCall_FunctionGemma(out.answer);
      break;
    case MF::QWEN3:
    case MF::QWEN2_5:
    case MF::SMOLLM3:
      out.tool_call_raw = extractToolCall_HermesXml(out.answer);
      break;
    default:
      break;
  }

  return out;
}

}  // namespace edgekernel::litertlm

#endif  // EDGEKERNEL_WITH_LITERTLM
