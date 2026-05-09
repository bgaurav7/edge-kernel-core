#include <doctest/doctest.h>

#ifdef CK_WITH_LITERTLM

#include "LiteRtLmModelFamily.h"

namespace {

namespace ck = cortexkernel::litertlm;
using MF = ck::LiteRtLmModelFamily;

}  // namespace

TEST_SUITE("LiteRtLmModelFamily") {

  TEST_CASE("detectModelFamily — Qwen3 variants") {
    CHECK(ck::detectModelFamily("qwen3-8b.litertlm") == MF::QWEN3);
    CHECK(ck::detectModelFamily("Qwen3-4B-Instruct.task") == MF::QWEN3);
    CHECK(ck::detectModelFamily("/models/qwen3_1.7b_q4.litertlm") == MF::QWEN3);
  }

  TEST_CASE("detectModelFamily — Qwen2.5 variants") {
    CHECK(ck::detectModelFamily("Qwen2.5-7B.litertlm") == MF::QWEN2_5);
    CHECK(ck::detectModelFamily("qwen2.5-coder-1.5b.task") == MF::QWEN2_5);
  }

  TEST_CASE("detectModelFamily — Qwen2 variants") {
    CHECK(ck::detectModelFamily("qwen2-7b.litertlm") == MF::QWEN2);
    CHECK(ck::detectModelFamily("Qwen2-0.5B-Instruct.task") == MF::QWEN2);
  }

  TEST_CASE("detectModelFamily — Gemma4 variants") {
    CHECK(ck::detectModelFamily("gemma4-12b.litertlm") == MF::GEMMA4);
    CHECK(ck::detectModelFamily("gemma-4-2b-it.task") == MF::GEMMA4);
  }

  TEST_CASE("detectModelFamily — Gemma3 / 3n variants") {
    CHECK(ck::detectModelFamily("gemma3-4b-it.litertlm") == MF::GEMMA3);
    CHECK(ck::detectModelFamily("gemma-3n-e2b.task") == MF::GEMMA3);
    CHECK(ck::detectModelFamily("gemma3n_2b.litertlm") == MF::GEMMA3);
    // Unversioned "gemma" → treated as Gemma3
    CHECK(ck::detectModelFamily("gemma-instruct.litertlm") == MF::GEMMA3);
  }

  TEST_CASE("detectModelFamily — Gemma2 variants") {
    CHECK(ck::detectModelFamily("gemma2-2b-it.litertlm") == MF::GEMMA2);
    CHECK(ck::detectModelFamily("gemma-2-9b.task") == MF::GEMMA2);
  }

  TEST_CASE("detectModelFamily — DeepSeek-R1 variants") {
    CHECK(ck::detectModelFamily("deepseek-r1-distill-qwen-7b.litertlm") == MF::DEEPSEEK_R1);
    CHECK(ck::detectModelFamily("DeepSeek-R1-1.5B.task") == MF::DEEPSEEK_R1);
  }

  TEST_CASE("detectModelFamily — SmolLM variants") {
    CHECK(ck::detectModelFamily("smollm3-3b.litertlm") == MF::SMOLLM3);
    CHECK(ck::detectModelFamily("SmolLM2-1.7B.task") == MF::SMOLLM2);
    CHECK(ck::detectModelFamily("smol-lm-2-360m.litertlm") == MF::SMOLLM2);
  }

  TEST_CASE("detectModelFamily — Phi variants") {
    CHECK(ck::detectModelFamily("phi-4-mini.litertlm") == MF::PHI4);
    CHECK(ck::detectModelFamily("phi-3.5-mini-it.task") == MF::PHI3_5);
    CHECK(ck::detectModelFamily("phi3-3.8b.litertlm") == MF::PHI3);
  }

  TEST_CASE("detectModelFamily — Llama3") {
    CHECK(ck::detectModelFamily("llama3-8b-instruct.litertlm") == MF::LLAMA3);
    CHECK(ck::detectModelFamily("Llama-3.1-8B.task") == MF::LLAMA3);
  }

  TEST_CASE("detectModelFamily — Mistral") {
    CHECK(ck::detectModelFamily("mistral-7b-v0.3.litertlm") == MF::MISTRAL);
  }

  TEST_CASE("detectModelFamily — Falcon") {
    CHECK(ck::detectModelFamily("falcon3-7b.litertlm") == MF::FALCON3);
    CHECK(ck::detectModelFamily("falcon-3b.litertlm") == MF::FALCON3);
  }

  TEST_CASE("detectModelFamily — GENERIC fallback") {
    CHECK(ck::detectModelFamily("unknown-model-1b.litertlm") == MF::GENERIC);
    CHECK(ck::detectModelFamily("custom_lm.task") == MF::GENERIC);
  }

  TEST_CASE("familySupportsThinking") {
    CHECK(ck::familySupportsThinking(MF::GEMMA4) == true);
    CHECK(ck::familySupportsThinking(MF::QWEN3) == true);
    CHECK(ck::familySupportsThinking(MF::DEEPSEEK_R1) == true);
    CHECK(ck::familySupportsThinking(MF::SMOLLM3) == true);
    CHECK(ck::familySupportsThinking(MF::GEMMA3) == false);
    CHECK(ck::familySupportsThinking(MF::GENERIC) == false);
  }

  TEST_CASE("thinkingTokens — Gemma4 channel tokens") {
    std::string start, end;
    ck::thinkingTokens(MF::GEMMA4, start, end);
    CHECK(start == "<|channel>thought\n");
    CHECK(end == "<channel|>");
  }

  TEST_CASE("thinkingTokens — Qwen3") {
    std::string start, end;
    ck::thinkingTokens(MF::QWEN3, start, end);
    CHECK(start == "<think>\n");
    CHECK(end == "</think>");
  }

  TEST_CASE("thinkingTokens — DeepSeek-R1") {
    std::string start, end;
    ck::thinkingTokens(MF::DEEPSEEK_R1, start, end);
    CHECK(start == "<think>");
    CHECK(end == "</think>");
  }

  TEST_CASE("thinkingTokens — non-thinking family") {
    std::string start, end;
    ck::thinkingTokens(MF::GEMMA3, start, end);
    CHECK(start.empty());
    CHECK(end.empty());
  }

  TEST_CASE("familyUsesThinkingTemplateVar — only Qwen3") {
    CHECK(ck::familyUsesThinkingTemplateVar(MF::QWEN3) == true);
    CHECK(ck::familyUsesThinkingTemplateVar(MF::DEEPSEEK_R1) == false);
    CHECK(ck::familyUsesThinkingTemplateVar(MF::SMOLLM3) == false);
    CHECK(ck::familyUsesThinkingTemplateVar(MF::GEMMA4) == false);
  }

  TEST_CASE("enable_thinking=false injects 'false' into extra_context for Qwen3") {
    // Verifies that familyUsesThinkingTemplateVar() is the right guard for
    // bidirectional injection: Qwen3 needs "false" explicitly so the Jinja
    // template sees the variable as defined and emits an empty think block
    // rather than reasoning tokens.
    CHECK(ck::familyUsesThinkingTemplateVar(MF::QWEN3));
    // Non-template-var families must NOT receive the extra_context key.
    CHECK_FALSE(ck::familyUsesThinkingTemplateVar(MF::DEEPSEEK_R1));
    CHECK_FALSE(ck::familyUsesThinkingTemplateVar(MF::SMOLLM3));
  }
}

#endif  // CK_WITH_LITERTLM
