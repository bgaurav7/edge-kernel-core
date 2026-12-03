#include <doctest/doctest.h>

#ifdef EDGEKERNEL_WITH_LITERTLM

#include <edgekernel/core/ai/AiSettings.h>

#include <string>

#include "LiteRtLmModelFamily.h"

namespace {

namespace ai = ::edgekernel::core::ai;
namespace litertlm = ::edgekernel::litertlm;
using MF = ai::AiModelFamily;

}  // namespace

TEST_SUITE("LiteRtLmModelFamily") {
  TEST_CASE("detectModelFamily — Qwen 3 patterns") {
    CHECK(litertlm::detectModelFamily("qwen3-8b.task") == MF::QWEN3);
    CHECK(litertlm::detectModelFamily("Qwen3-4B-Instruct.task") == MF::QWEN3);
    CHECK(litertlm::detectModelFamily("/models/qwen3_1.7b_q4.task") ==
          MF::QWEN3);
  }

  TEST_CASE("detectModelFamily — Qwen 2.5 patterns") {
    CHECK(litertlm::detectModelFamily("Qwen2.5-7B.task") == MF::QWEN2_5);
    CHECK(litertlm::detectModelFamily("qwen2.5-coder-1.5b.task") ==
          MF::QWEN2_5);
  }

  TEST_CASE("detectModelFamily — Qwen 2 patterns") {
    CHECK(litertlm::detectModelFamily("qwen2-7b.task") == MF::QWEN2);
    CHECK(litertlm::detectModelFamily("Qwen2-0.5B-Instruct.task") == MF::QWEN2);
  }

  TEST_CASE("detectModelFamily — Gemma 4 patterns") {
    CHECK(litertlm::detectModelFamily("gemma4-12b.task") == MF::GEMMA4);
    CHECK(litertlm::detectModelFamily("gemma-4-2b-it.task") == MF::GEMMA4);
  }

  TEST_CASE("detectModelFamily — Gemma 3 patterns") {
    CHECK(litertlm::detectModelFamily("gemma3-4b.task") == MF::GEMMA3);
    CHECK(litertlm::detectModelFamily("gemma-3-1b-it.task") == MF::GEMMA3);
  }

  TEST_CASE("detectModelFamily — DeepSeek R1 patterns") {
    CHECK(litertlm::detectModelFamily("deepseek-r1-distill-llama-8b.task") ==
          MF::DEEPSEEK_R1);
    CHECK(litertlm::detectModelFamily("DeepSeek-R1-Distill-Qwen-1.5B.task") ==
          MF::DEEPSEEK_R1);
  }

  TEST_CASE("detectModelFamily — SmolLM 3 patterns") {
    CHECK(litertlm::detectModelFamily("SmolLM3-1.7B-Instruct.task") ==
          MF::SMOLLM3);
    CHECK(litertlm::detectModelFamily("smollm-3-135m.task") == MF::SMOLLM3);
  }

  TEST_CASE("detectModelFamily — case insensitivity") {
    CHECK(litertlm::detectModelFamily("QWEN3.TASK") == MF::QWEN3);
    CHECK(litertlm::detectModelFamily("GEMMA-4.task") == MF::GEMMA4);
  }

  TEST_CASE("detectModelFamily — fallback to GENERIC") {
    CHECK(litertlm::detectModelFamily("unknown-model.task") == MF::GENERIC);
    CHECK(litertlm::detectModelFamily("") == MF::GENERIC);
  }

  TEST_CASE("familySupportsThinking") {
    CHECK(litertlm::familySupportsThinking(MF::QWEN3));
    CHECK(litertlm::familySupportsThinking(MF::GEMMA4));
    CHECK(litertlm::familySupportsThinking(MF::DEEPSEEK_R1));
    CHECK(litertlm::familySupportsThinking(MF::SMOLLM3));

    CHECK_FALSE(litertlm::familySupportsThinking(MF::GEMMA2));
    CHECK_FALSE(litertlm::familySupportsThinking(MF::QWEN2));
    CHECK_FALSE(litertlm::familySupportsThinking(MF::GENERIC));
  }

  TEST_CASE("thinkingTokens") {
    std::string s, e;

    litertlm::thinkingTokens(MF::GEMMA4, s, e);
    CHECK(s == "<|channel>thought\n");
    CHECK(e == "<channel|>");

    litertlm::thinkingTokens(MF::QWEN3, s, e);
    CHECK(s == "<think>\n");
    CHECK(e == "</think>");

    litertlm::thinkingTokens(MF::DEEPSEEK_R1, s, e);
    CHECK(s == "<think>");
    CHECK(e == "</think>");

    litertlm::thinkingTokens(MF::GEMMA2, s, e);
    CHECK(s.empty());
    CHECK(e.empty());
  }

  TEST_CASE("familyUsesThinkingTemplateVar") {
    CHECK(litertlm::familyUsesThinkingTemplateVar(MF::QWEN3));
    CHECK_FALSE(litertlm::familyUsesThinkingTemplateVar(MF::GEMMA4));
    CHECK_FALSE(litertlm::familyUsesThinkingTemplateVar(MF::DEEPSEEK_R1));
  }
}

#endif
