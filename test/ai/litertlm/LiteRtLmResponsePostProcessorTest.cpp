#include <doctest/doctest.h>

#ifdef LITEKERNEL_WITH_LITERTLM

#include "LiteRtLmResponsePostProcessor.h"

namespace ai = ::litekernel::core::ai;
namespace litertlm = ::litekernel::litertlm;
using MF = ai::AiModelFamily;

// ── trimLeadingNewline
// ────────────────────────────────────────────────────────

TEST_SUITE("LiteRtLmResponsePostProcessor — trimLeadingNewline") {
  using PP = litertlm::LiteRtLmResponsePostProcessor;

  TEST_CASE("trims single leading newline") {
    CHECK(PP::trimLeadingNewline("\nhello") == "hello");
  }

  TEST_CASE("trims only one newline") {
    CHECK(PP::trimLeadingNewline("\n\nhello") == "\nhello");
  }

  TEST_CASE("no leading newline — unchanged") {
    CHECK(PP::trimLeadingNewline("hello") == "hello");
  }

  TEST_CASE("empty string — unchanged") {
    CHECK(PP::trimLeadingNewline("").empty());
  }
}

// ── extractThinkBlock_Gemma4
// ──────────────────────────────────────────────────

TEST_SUITE("LiteRtLmResponsePostProcessor — extractThinkBlock_Gemma4") {
  using PP = litertlm::LiteRtLmResponsePostProcessor;

  TEST_CASE("extracts thought channel block") {
    auto r = PP::extractThinkBlock_Gemma4(
        "<|channel>thought\nI am reasoning\n<channel|>The answer is 42.");
    CHECK(r.answer == "The answer is 42.");
    CHECK(r.thinking_content == "I am reasoning\n");
    CHECK(!r.thinking_content.empty());
  }

  TEST_CASE("no thought channel — answer is raw text") {
    auto r = PP::extractThinkBlock_Gemma4("plain response");
    CHECK(r.answer == "plain response");
    CHECK(r.thinking_content.empty());
    CHECK(r.thinking_content.empty());
  }

  TEST_CASE("unclosed channel block — rest becomes thinking") {
    auto r =
        PP::extractThinkBlock_Gemma4("<|channel>thought\nunclosed reasoning");
    CHECK(r.answer.empty());
    CHECK(r.thinking_content == "unclosed reasoning");
    CHECK(!r.thinking_content.empty());
  }

  TEST_CASE("leading newline after close tag stripped") {
    auto r = PP::extractThinkBlock_Gemma4(
        "<|channel>thought\nthought<channel|>\nfinal text");
    CHECK(r.answer == "final text");
    CHECK(r.thinking_content == "thought");
    CHECK(!r.thinking_content.empty());
  }

  TEST_CASE("does NOT strip standard think tokens") {
    // Gemma4 uses channel tokens; <think>…</think> should NOT be stripped here.
    auto r = PP::extractThinkBlock_Gemma4("<think>reasoning</think>answer");
    CHECK(r.answer == "<think>reasoning</think>answer");
    CHECK(r.thinking_content.empty());
  }
}

// ── extractThinkBlock_Standard
// ────────────────────────────────────────────────

TEST_SUITE("LiteRtLmResponsePostProcessor — extractThinkBlock_Standard") {
  using PP = litertlm::LiteRtLmResponsePostProcessor;

  TEST_CASE("Qwen3 — strips <think>\\n…</think>") {
    auto r = PP::extractThinkBlock_Standard(
        "<think>\nstep A\nstep B\n</think>Final answer.", "<think>\n",
        "</think>");
    CHECK(r.answer == "Final answer.");
    CHECK(r.thinking_content == "step A\nstep B\n");
    CHECK(!r.thinking_content.empty());
  }

  TEST_CASE("DeepSeek-R1 / SmolLM3 — strips <think>…</think>") {
    auto r = PP::extractThinkBlock_Standard(
        "<think>I think carefully.</think>42", "<think>", "</think>");
    CHECK(r.answer == "42");
    CHECK(r.thinking_content == "I think carefully.");
    CHECK(!r.thinking_content.empty());
  }

  TEST_CASE("no think block — answer is raw text") {
    auto r =
        PP::extractThinkBlock_Standard("plain text", "<think>", "</think>");
    CHECK(r.answer == "plain text");
    CHECK(r.thinking_content.empty());
    CHECK(r.thinking_content.empty());
  }

  TEST_CASE("unclosed block — rest becomes thinking") {
    auto r = PP::extractThinkBlock_Standard("before<think>unclosed", "<think>",
                                            "</think>");
    CHECK(r.answer == "before");
    CHECK(r.thinking_content == "unclosed");
    CHECK(!r.thinking_content.empty());
  }

  TEST_CASE("leading newline after close tag is trimmed") {
    auto r = PP::extractThinkBlock_Standard("<think>thought</think>\nresult",
                                            "<think>", "</think>");
    CHECK(r.answer == "result");
    CHECK(r.thinking_content == "thought");
  }

  TEST_CASE("text before the block is preserved") {
    auto r = PP::extractThinkBlock_Standard("preamble<think>hidden</think>rest",
                                            "<think>", "</think>");
    CHECK(r.answer == "preamblerest");
    CHECK(r.thinking_content == "hidden");
  }
}

// ── process() (Mode A)
// ────────────────────────────────────────────────────────

TEST_SUITE("LiteRtLmResponsePostProcessor — process (Mode A)") {
  using PP = litertlm::LiteRtLmResponsePostProcessor;

  TEST_CASE("GEMMA4 — extracts gemma4 channel block") {
    auto r = PP::process("<|channel>thought\nreasoning<channel|>answer text",
                         MF::GEMMA4);
    CHECK(r.answer == "answer text");
    CHECK(r.thinking_content == "reasoning");
    CHECK(!r.thinking_content.empty());
  }

  TEST_CASE("GEMMA4 — does NOT strip <think>…</think>") {
    auto r = PP::process("<think>wrong token</think>answer", MF::GEMMA4);
    CHECK(r.answer == "<think>wrong token</think>answer");
    CHECK(r.thinking_content.empty());
  }

  TEST_CASE("DEEPSEEK_R1 — extracts <think>…</think>") {
    auto r =
        PP::process("<think>deep reasoning</think>conclusion", MF::DEEPSEEK_R1);
    CHECK(r.answer == "conclusion");
    CHECK(r.thinking_content == "deep reasoning");
    CHECK(!r.thinking_content.empty());
  }

  TEST_CASE("QWEN3 — extracts <think>\\n…</think>") {
    auto r =
        PP::process("<think>\nqwen reasoning\n</think>qwen answer", MF::QWEN3);
    CHECK(r.answer == "qwen answer");
    CHECK(r.thinking_content == "\nqwen reasoning\n");
    CHECK(!r.thinking_content.empty());
  }

  TEST_CASE("SMOLLM3 — extracts <think>…</think>") {
    auto r = PP::process("<think>smol thought</think>smol answer", MF::SMOLLM3);
    CHECK(r.answer == "smol answer");
    CHECK(r.thinking_content == "smol thought");
    CHECK(!r.thinking_content.empty());
  }

  TEST_CASE("GEMMA3 — no stripping, passthrough") {
    auto r = PP::process("<think>should stay</think>answer", MF::GEMMA3);
    CHECK(r.answer == "<think>should stay</think>answer");
    CHECK(r.thinking_content.empty());
  }

  TEST_CASE("PHI4 — no stripping, passthrough") {
    auto r = PP::process("phi response", MF::PHI4);
    CHECK(r.answer == "phi response");
    CHECK(r.thinking_content.empty());
  }

  TEST_CASE(
      "Mode A — tool_call_raw always empty (Conversation API handles tool "
      "calls)") {
    auto r = PP::process("<tool_call>some call</tool_call>", MF::QWEN3);
    CHECK(r.tool_call_raw.empty());
  }

  TEST_CASE("Mode A — had_turn_delimiters always false") {
    auto r =
        PP::process("<start_of_turn>model\nhello<end_of_turn>", MF::GEMMA3);
    CHECK(!r.had_turn_delimiters);
  }
}

// ── Turn delimiter helpers (Mode B) ──────────────────────────────────────────

TEST_SUITE("LiteRtLmResponsePostProcessor — turn delimiters (Mode B)") {
  using PP = litertlm::LiteRtLmResponsePostProcessor;

  TEST_CASE("Gemma — strips start_of_turn prefix and end_of_turn suffix") {
    auto r = PP::stripTurnDelimiters_Gemma(
        "<start_of_turn>model\nhello<end_of_turn>");
    CHECK(r == "hello");
  }

  TEST_CASE("Gemma — no delimiters — unchanged") {
    auto r = PP::stripTurnDelimiters_Gemma("plain text");
    CHECK(r == "plain text");
  }

  TEST_CASE("Gemma — only prefix present") {
    auto r = PP::stripTurnDelimiters_Gemma("<start_of_turn>model\nhello");
    CHECK(r == "hello");
  }

  TEST_CASE("Gemma — only suffix present") {
    auto r = PP::stripTurnDelimiters_Gemma("hello<end_of_turn>");
    CHECK(r == "hello");
  }

  TEST_CASE("QwenStyle — strips im_start prefix and im_end suffix") {
    auto r = PP::stripTurnDelimiters_QwenStyle(
        "<|im_start|>assistant\nhello<|im_end|>");
    CHECK(r == "hello");
  }

  TEST_CASE("QwenStyle — no delimiters — unchanged") {
    auto r = PP::stripTurnDelimiters_QwenStyle("plain text");
    CHECK(r == "plain text");
  }

  TEST_CASE("QwenStyle — only prefix") {
    auto r = PP::stripTurnDelimiters_QwenStyle("<|im_start|>assistant\nhello");
    CHECK(r == "hello");
  }

  TEST_CASE("QwenStyle — only suffix") {
    auto r = PP::stripTurnDelimiters_QwenStyle("hello<|im_end|>");
    CHECK(r == "hello");
  }
}

// ── Tool call helpers (Mode B)
// ────────────────────────────────────────────────

TEST_SUITE("LiteRtLmResponsePostProcessor — tool call helpers (Mode B)") {
  using PP = litertlm::LiteRtLmResponsePostProcessor;

  TEST_CASE("extractToolCall_Gemma4 — extracts content") {
    auto r = PP::extractToolCall_Gemma4(
        "<|tool_call|>{\"fn\":\"get_weather\"}<tool_call|>");
    CHECK(r == "{\"fn\":\"get_weather\"}");
  }

  TEST_CASE("extractToolCall_Gemma4 — no token — empty") {
    CHECK(PP::extractToolCall_Gemma4("no tool call here").empty());
  }

  TEST_CASE("extractToolCall_Gemma4 — unclosed — rest of string") {
    auto r = PP::extractToolCall_Gemma4("<|tool_call|>unclosed content");
    CHECK(r == "unclosed content");
  }

  TEST_CASE("extractToolCall_FunctionGemma — extracts content") {
    auto r = PP::extractToolCall_FunctionGemma(
        "[TOOL_CALL]{\"action\":\"search\"}[/TOOL_CALL]");
    CHECK(r == "{\"action\":\"search\"}");
  }

  TEST_CASE("extractToolCall_FunctionGemma — no token — empty") {
    CHECK(PP::extractToolCall_FunctionGemma("no tool here").empty());
  }

  TEST_CASE("extractToolCall_HermesXml — extracts content") {
    auto r = PP::extractToolCall_HermesXml(
        "<tool_call>{\"name\":\"calc\"}</tool_call>");
    CHECK(r == "{\"name\":\"calc\"}");
  }

  TEST_CASE("extractToolCall_HermesXml — no token — empty") {
    CHECK(PP::extractToolCall_HermesXml("regular text").empty());
  }

  TEST_CASE("extractToolCall_HermesXml — unclosed — rest of string") {
    auto r = PP::extractToolCall_HermesXml("<tool_call>partial");
    CHECK(r == "partial");
  }
}

// ── processRaw() (Mode B) ────────────────────────────────────────────────────

TEST_SUITE("LiteRtLmResponsePostProcessor — processRaw (Mode B)") {
  using PP = litertlm::LiteRtLmResponsePostProcessor;

  TEST_CASE("GEMMA4 — full pipeline: delimiters + channel think + tool call") {
    const std::string raw =
        "<start_of_turn>model\n"
        "<|channel>thought\nreasoning<channel|>"
        "<|tool_call|>{\"fn\":\"search\"}<tool_call|>"
        "<end_of_turn>";
    auto r = PP::processRaw(raw, MF::GEMMA4);
    CHECK(r.had_turn_delimiters);
    CHECK(!r.thinking_content.empty());
    CHECK(r.thinking_content == "reasoning");
    CHECK(r.tool_call_raw == "{\"fn\":\"search\"}");
  }

  TEST_CASE("QWEN3 — delimiters + think + hermes tool call in correct order") {
    // Think tokens inside the <think> block must NOT be confused with tool
    // calls.
    const std::string raw =
        "<|im_start|>assistant\n"
        "<think>\n<tool_call>fake inside thinking</tool_call>\n</think>"
        "<tool_call>real call</tool_call>"
        "<|im_end|>";
    auto r = PP::processRaw(raw, MF::QWEN3);
    CHECK(r.had_turn_delimiters);
    CHECK(!r.thinking_content.empty());
    // Tool call in thinking content must NOT be extracted as tool_call_raw.
    // Only the real call AFTER the think block is extracted.
    CHECK(r.tool_call_raw == "real call");
  }

  TEST_CASE(
      "GEMMA3 — delimiters stripped, no think block, function-gemma tool") {
    const std::string raw =
        "<start_of_turn>model\n"
        "[TOOL_CALL]{\"action\":\"run\"}[/TOOL_CALL]"
        "<end_of_turn>";
    auto r = PP::processRaw(raw, MF::GEMMA3);
    CHECK(r.had_turn_delimiters);
    CHECK(r.thinking_content.empty());
    CHECK(r.tool_call_raw == "{\"action\":\"run\"}");
  }

  TEST_CASE("DEEPSEEK_R1 — QwenStyle delimiters + think block") {
    const std::string raw =
        "<|im_start|>assistant\n"
        "<think>deep thought</think>"
        "final answer"
        "<|im_end|>";
    auto r = PP::processRaw(raw, MF::DEEPSEEK_R1);
    CHECK(r.had_turn_delimiters);
    CHECK(!r.thinking_content.empty());
    CHECK(r.thinking_content == "deep thought");
    CHECK(r.answer == "final answer");
    CHECK(r.tool_call_raw.empty());
  }

  TEST_CASE("GENERIC — no delimiters stripped, no think, no tool call") {
    auto r = PP::processRaw("plain generic response", MF::GENERIC);
    CHECK(!r.had_turn_delimiters);
    CHECK(r.thinking_content.empty());
    CHECK(r.tool_call_raw.empty());
    CHECK(r.answer == "plain generic response");
  }

  TEST_CASE("had_turn_delimiters false when no delimiters present") {
    auto r = PP::processRaw("hello world", MF::QWEN3);
    CHECK(!r.had_turn_delimiters);
  }
}

#endif  // LITEKERNEL_WITH_LITERTLM
