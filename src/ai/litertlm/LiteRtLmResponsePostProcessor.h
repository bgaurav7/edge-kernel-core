#pragma once

#ifdef EDGEKERNEL_WITH_LITERTLM

#include <edgekernel/core/ai/AiSettings.h>

#include <string>

namespace edgekernel::litertlm {

namespace ai = ::edgekernel::core::ai;
struct ProcessedResponse {
  std::string answer;            // text after all special blocks removed
  std::string thinking_content;  // content inside think block (empty if none)

  // Populated by processRaw() (Mode B) only — empty for process() (Mode A).
  std::string tool_call_raw;         // raw tool-call content if found in text
  bool had_turn_delimiters = false;  // whether turn delimiters were stripped
};

// ─────────────────────────────────────────────────────────────────────────────

// Single class responsible for all response post-processing across every model
// family. Two modes:
//
//  Mode A — Conversation API path (current EdgeKernel path on all platforms).
//    The Conversation API handles turn-delimiter stripping and structured tool-
//    call parsing automatically. Mode A only needs to extract / strip thinking
//    blocks from the raw text returned in response["content"].
//    Call: process(raw_text, family)
//
//  Mode B — Raw Session API path (iOS C++ path, standalone binary).
//    Nothing is stripped by the runtime. Mode B handles turn delimiters,
//    thinking blocks, and tool-call token parsing in one pipeline.
//    Call: processRaw(raw_text, family)
//    TODO: wire when iOS raw Session API path is implemented.
struct LiteRtLmResponsePostProcessor {
  // ── Primary entry points ──────────────────────────────────────────────────

  // Mode A: Conversation API path. Handles thinking block extraction only.
  // Does NOT strip turn delimiters (Conversation API already did it).
  // Does NOT parse tool-call tokens (Conversation API returns structured JSON).
  static ProcessedResponse process(const std::string& raw_text,
                                   ai::AiModelFamily family);

  // Mode B: Raw Session API path. Handles the full pipeline:
  //   turn-delimiter stripping → thinking extraction → tool-call extraction.
  // Not currently wired — implement helpers now, wire when iOS Session API
  // lands.
  // TODO: wire when iOS raw Session API path is implemented.
  static ProcessedResponse processRaw(const std::string& raw_text,
                                      ai::AiModelFamily family);

  // ── Thinking block helpers — static, unit-testable without a model ─────────

  // Gemma 4: extracts <|channel>thought\n…<channel|> block.
  // Returns immediately after extraction (no further scanning needed in Mode
  // A).
  static ProcessedResponse extractThinkBlock_Gemma4(const std::string& text);

  // Standard: extracts <think>…</think> (or variant tokens) block.
  // Used by Qwen3, SmolLM3, DeepSeek-R1.
  static ProcessedResponse extractThinkBlock_Standard(const std::string& text,
                                                      const std::string& start,
                                                      const std::string& end);

  // ── Turn delimiter helpers (Mode B only) ─────────────────────────────────

  // Gemma family: strips <start_of_turn>model\n prefix and <end_of_turn>
  // suffix.
  static std::string stripTurnDelimiters_Gemma(const std::string& text);

  // Qwen/Phi/DeepSeek style: strips <|im_start|>assistant\n prefix and
  // <|im_end|>.
  static std::string stripTurnDelimiters_QwenStyle(const std::string& text);

  // ── Tool call helpers (Mode B only) ──────────────────────────────────────

  // Gemma 4: extracts <|tool_call|>…<tool_call|> content.
  static std::string extractToolCall_Gemma4(const std::string& text);

  // Function-Gemma (constrained-decoding format): extracts
  // [TOOL_CALL]…[/TOOL_CALL].
  static std::string extractToolCall_FunctionGemma(const std::string& text);

  // Hermes XML style (Qwen3, Qwen2.5, SmolLM3): extracts
  // <tool_call>…</tool_call>.
  static std::string extractToolCall_HermesXml(const std::string& text);

  // ── Utility ───────────────────────────────────────────────────────────────

  // Removes a single leading '\n' from text (answer text after a close tag
  // typically starts with a newline that should not appear in the response).
  static std::string trimLeadingNewline(const std::string& text);
};

}  // namespace edgekernel::litertlm

#endif  // EDGEKERNEL_WITH_LITERTLM
