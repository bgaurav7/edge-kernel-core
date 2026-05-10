#include <doctest/doctest.h>

#include "LiteRtLmTokenEstimator.h"

#include <com/cortexswarm/cortexkernel/core/ChatMessage.h>
#include <com/cortexswarm/cortexkernel/core/ChatRole.h>
#include <com/cortexswarm/cortexkernel/core/ContentPart.h>
#include <com/cortexswarm/cortexkernel/core/ContentPartType.h>

#include <string>
#include <vector>

namespace ck_core = com::cortexswarm::cortexkernel::core;
namespace ck_lm = cortexkernel::litertlm;

namespace {

ck_core::ChatMessage makeText(ck_core::ChatRole role, const std::string& text) {
  ck_core::ContentPart part;
  part.type = ck_core::ContentPartType::TEXT;
  part.text = text;
  ck_core::ChatMessage msg;
  msg.role = role;
  msg.parts = {part};
  return msg;
}

ck_core::ChatMessage makeImage(ck_core::ChatRole role) {
  ck_core::ContentPart part;
  part.type = ck_core::ContentPartType::IMAGE;
  ck_core::ChatMessage msg;
  msg.role = role;
  msg.parts = {part};
  return msg;
}

ck_core::ChatMessage makeAudio(ck_core::ChatRole role) {
  ck_core::ContentPart part;
  part.type = ck_core::ContentPartType::AUDIO;
  ck_core::ChatMessage msg;
  msg.role = role;
  msg.parts = {part};
  return msg;
}

ck_core::ChatMessage makeImageText(ck_core::ChatRole role, const std::string& text) {
  ck_core::ContentPart img;
  img.type = ck_core::ContentPartType::IMAGE;
  ck_core::ContentPart txt;
  txt.type = ck_core::ContentPartType::TEXT;
  txt.text = text;
  ck_core::ChatMessage msg;
  msg.role = role;
  msg.parts = {img, txt};
  return msg;
}

using R = ck_core::ChatRole;

}  // namespace

TEST_SUITE("LiteRtLmTokenEstimator") {

  TEST_CASE("constants have expected values") {
    CHECK(ck_lm::LiteRtLmTokenEstimator::kImageTokens == 256);
    CHECK(ck_lm::LiteRtLmTokenEstimator::kAudioTokens == 128);
    CHECK(ck_lm::LiteRtLmTokenEstimator::kCharsPerToken == 4);
    CHECK(ck_lm::LiteRtLmTokenEstimator::kMessageOverhead == 2);
    CHECK(ck_lm::LiteRtLmTokenEstimator::kCompiledKvWindow == 512);
    CHECK(ck_lm::LiteRtLmTokenEstimator::kDecodeReserve == 80);
    CHECK(ck_lm::LiteRtLmTokenEstimator::kSafePrefillBudget == 432);
  }

  TEST_CASE("empty history → 0 tokens") {
    CHECK(ck_lm::LiteRtLmTokenEstimator::estimatePrefill({}) == 0);
  }

  TEST_CASE("estimateText: empty string → 0") {
    CHECK(ck_lm::LiteRtLmTokenEstimator::estimateText("") == 0);
  }

  TEST_CASE("estimateText: ceiling division") {
    // 4 chars → 1 token
    CHECK(ck_lm::LiteRtLmTokenEstimator::estimateText("abcd") == 1);
    // 5 chars → ceil(5/4) = 2
    CHECK(ck_lm::LiteRtLmTokenEstimator::estimateText("abcde") == 2);
    // 8 chars → 2
    CHECK(ck_lm::LiteRtLmTokenEstimator::estimateText("abcdefgh") == 2);
    // 9 chars → 3
    CHECK(ck_lm::LiteRtLmTokenEstimator::estimateText("abcdefghi") == 3);
    // 1 char → 1
    CHECK(ck_lm::LiteRtLmTokenEstimator::estimateText("a") == 1);
  }

  TEST_CASE("estimateMessage: text-only = overhead + text tokens") {
    // "hello" = 5 chars → ceil(5/4) = 2 text tokens + 2 overhead = 4
    auto msg = makeText(R::USER, "hello");
    CHECK(ck_lm::LiteRtLmTokenEstimator::estimateMessage(msg) == 4);
  }

  TEST_CASE("estimateMessage: image = overhead + kImageTokens") {
    auto msg = makeImage(R::USER);
    CHECK(ck_lm::LiteRtLmTokenEstimator::estimateMessage(msg) ==
          2 + ck_lm::LiteRtLmTokenEstimator::kImageTokens);
  }

  TEST_CASE("estimateMessage: audio = overhead + kAudioTokens") {
    auto msg = makeAudio(R::USER);
    CHECK(ck_lm::LiteRtLmTokenEstimator::estimateMessage(msg) ==
          2 + ck_lm::LiteRtLmTokenEstimator::kAudioTokens);
  }

  TEST_CASE("estimateMessage: image + text = overhead + kImageTokens + text tokens") {
    // "describe" = 8 chars → 2 tokens; + 256 + 2 = 260
    auto msg = makeImageText(R::USER, "describe");
    CHECK(ck_lm::LiteRtLmTokenEstimator::estimateMessage(msg) == 260);
  }

  TEST_CASE("estimateMessage: empty text parts have no overhead beyond message overhead") {
    auto msg = makeText(R::USER, "");
    CHECK(ck_lm::LiteRtLmTokenEstimator::estimateMessage(msg) ==
          ck_lm::LiteRtLmTokenEstimator::kMessageOverhead);
  }

  TEST_CASE("CMB-007: 60 reps exceeds kSafePrefillBudget") {
    // CMB-007 root cause: 60 × "This is a test sentence. " (24 chars) = 1440 chars text
    // + image (256 tokens) + overhead. This exceeds the 512 compiled KV window.
    std::string rep(24, 'x');  // 24-char proxy matching ~6 tokens per rep
    std::string sixty_reps;
    for (int i = 0; i < 60; ++i) sixty_reps += rep;

    ck_core::ContentPart img;
    img.type = ck_core::ContentPartType::IMAGE;
    ck_core::ContentPart txt;
    txt.type = ck_core::ContentPartType::TEXT;
    txt.text = sixty_reps;
    ck_core::ChatMessage msg;
    msg.role = R::USER;
    msg.parts = {img, txt};

    int estimate = ck_lm::LiteRtLmTokenEstimator::estimateMessage(msg);
    CHECK(estimate > ck_lm::LiteRtLmTokenEstimator::kSafePrefillBudget);
  }

  TEST_CASE("CMB-007: 20 reps within kSafePrefillBudget") {
    std::string rep(24, 'x');
    std::string twenty_reps;
    for (int i = 0; i < 20; ++i) twenty_reps += rep;

    ck_core::ContentPart img;
    img.type = ck_core::ContentPartType::IMAGE;
    ck_core::ContentPart txt;
    txt.type = ck_core::ContentPartType::TEXT;
    txt.text = twenty_reps;
    ck_core::ChatMessage msg;
    msg.role = R::USER;
    msg.parts = {img, txt};

    int estimate = ck_lm::LiteRtLmTokenEstimator::estimateMessage(msg);
    CHECK(estimate <= ck_lm::LiteRtLmTokenEstimator::kSafePrefillBudget);
  }

  TEST_CASE("effectiveBudget(0) returns kSafePrefillBudget") {
    CHECK(ck_lm::LiteRtLmTokenEstimator::effectiveBudget(0) ==
          ck_lm::LiteRtLmTokenEstimator::kSafePrefillBudget);
  }

  TEST_CASE("effectiveBudget(override) returns override when > 0") {
    CHECK(ck_lm::LiteRtLmTokenEstimator::effectiveBudget(1024) == 1024);
    CHECK(ck_lm::LiteRtLmTokenEstimator::effectiveBudget(100) == 100);
  }

  TEST_CASE("exceedsBudget: single small message does not exceed default budget") {
    std::vector<ck_core::ChatMessage> history = {makeText(R::USER, "hi")};
    CHECK_FALSE(ck_lm::LiteRtLmTokenEstimator::exceedsBudget(history));
  }

  TEST_CASE("exceedsBudget: history over custom budget") {
    std::vector<ck_core::ChatMessage> history = {makeText(R::USER, "hello world")};
    // "hello world" = 11 chars → 3 tokens + 2 overhead = 5 total; budget=4 → exceeds
    CHECK(ck_lm::LiteRtLmTokenEstimator::exceedsBudget(history, 4));
  }

  TEST_CASE("estimatePrefill: multi-turn history sums messages") {
    std::vector<ck_core::ChatMessage> history = {
        makeText(R::SYSTEM, ""),    // 2 overhead
        makeText(R::USER, "hi"),    // 2 overhead + 1 text = 3
        makeText(R::ASSISTANT, "hello"),  // 2 overhead + 2 text = 4
    };
    int expected = 2 + 3 + 4;
    CHECK(ck_lm::LiteRtLmTokenEstimator::estimatePrefill(history) == expected);
  }

}  // TEST_SUITE
