#include <cortexkernel/core/ai/ChatMessage.h>
#include <cortexkernel/core/ai/ContentPart.h>
#include <cortexkernel/core/ai/MetadataKeys.h>
#include <doctest/doctest.h>

#include <string>
#include <vector>

#include "LiteRtLmTokenEstimator.h"

namespace litertlm = ::cortexkernel::litertlm;

namespace {

namespace ai = ::cortexkernel::core::ai;

ai::ChatMessage makeText(ai::ChatRole role, const std::string& text) {
  ai::ContentPart part;
  part.type = ai::ContentPartType::TEXT;
  part.text = text;
  ai::ChatMessage msg;
  msg.role = role;
  msg.parts = {part};
  return msg;
}

ai::ChatMessage makeImage(ai::ChatRole role) {
  ai::ContentPart part;
  part.type = ai::ContentPartType::IMAGE;
  ai::ChatMessage msg;
  msg.role = role;
  msg.parts = {part};
  return msg;
}

ai::ChatMessage makeAudio(ai::ChatRole role) {
  ai::ContentPart part;
  part.type = ai::ContentPartType::AUDIO;
  ai::ChatMessage msg;
  msg.role = role;
  msg.parts = {part};
  return msg;
}

ai::ChatMessage makeImageText(ai::ChatRole role, const std::string& text) {
  ai::ContentPart img;
  img.type = ai::ContentPartType::IMAGE;
  ai::ContentPart txt;
  txt.type = ai::ContentPartType::TEXT;
  txt.text = text;
  ai::ChatMessage msg;
  msg.role = role;
  msg.parts = {img, txt};
  return msg;
}

using R = ai::ChatRole;

}  // namespace

TEST_SUITE("LiteRtLmTokenEstimator") {
  TEST_CASE("constants have expected values") {
    CHECK(litertlm::LiteRtLmTokenEstimator::kImageTokens == 256);
    CHECK(litertlm::LiteRtLmTokenEstimator::kAudioTokens == 128);
    CHECK(litertlm::LiteRtLmTokenEstimator::kCharsPerToken == 4);
    CHECK(litertlm::LiteRtLmTokenEstimator::kMessageOverhead == 2);
    CHECK(litertlm::LiteRtLmTokenEstimator::kCompiledKvWindow == 512);
    CHECK(litertlm::LiteRtLmTokenEstimator::kDecodeReserve == 80);
    CHECK(litertlm::LiteRtLmTokenEstimator::kSafePrefillBudget == 432);
  }

  TEST_CASE("empty history → 0 tokens") {
    CHECK(litertlm::LiteRtLmTokenEstimator::estimatePrefill({}) == 0);
  }

  TEST_CASE("estimateText: empty string → 0") {
    CHECK(litertlm::LiteRtLmTokenEstimator::estimateText("") == 0);
  }

  TEST_CASE("estimateText: ceiling division") {
    // 4 chars → 1 token
    CHECK(litertlm::LiteRtLmTokenEstimator::estimateText("abcd") == 1);
    // 5 chars → ceil(5/4) = 2
    CHECK(litertlm::LiteRtLmTokenEstimator::estimateText("abcde") == 2);
    // 8 chars → 2
    CHECK(litertlm::LiteRtLmTokenEstimator::estimateText("abcdefgh") == 2);
    // 9 chars → 3
    CHECK(litertlm::LiteRtLmTokenEstimator::estimateText("abcdefghi") == 3);
    // 1 char → 1
    CHECK(litertlm::LiteRtLmTokenEstimator::estimateText("a") == 1);
  }

  TEST_CASE("estimateMessage: text-only = overhead + text tokens") {
    // "hello" = 5 chars → ceil(5/4) = 2 text tokens + 2 overhead = 4
    auto msg = makeText(R::USER, "hello");
    CHECK(litertlm::LiteRtLmTokenEstimator::estimateMessage(msg) == 4);
  }

  TEST_CASE("estimateMessage: image = overhead + kImageTokens") {
    auto msg = makeImage(R::USER);
    CHECK(litertlm::LiteRtLmTokenEstimator::estimateMessage(msg) ==
          2 + litertlm::LiteRtLmTokenEstimator::kImageTokens);
  }

  TEST_CASE("estimateMessage: audio = overhead + kAudioTokens") {
    auto msg = makeAudio(R::USER);
    CHECK(litertlm::LiteRtLmTokenEstimator::estimateMessage(msg) ==
          2 + litertlm::LiteRtLmTokenEstimator::kAudioTokens);
  }

  TEST_CASE(
      "estimateMessage: image + text = overhead + kImageTokens + text tokens") {
    // "describe" = 8 chars → 2 tokens; + 256 + 2 = 260
    auto msg = makeImageText(R::USER, "describe");
    CHECK(litertlm::LiteRtLmTokenEstimator::estimateMessage(msg) == 260);
  }

  TEST_CASE(
      "estimateMessage: empty text parts have no overhead beyond message "
      "overhead") {
    auto msg = makeText(R::USER, "");
    CHECK(litertlm::LiteRtLmTokenEstimator::estimateMessage(msg) ==
          litertlm::LiteRtLmTokenEstimator::kMessageOverhead);
  }

  TEST_CASE("CMB-007: 60 reps exceeds kSafePrefillBudget") {
    // CMB-007 root cause: 60 × "This is a test sentence. " (24 chars) = 1440
    // chars text
    // + image (256 tokens) + overhead. This exceeds the 512 compiled KV window.
    std::string rep(24, 'x');  // 24-char proxy matching ~6 tokens per rep
    std::string sixty_reps;
    for (int i = 0; i < 60; ++i) sixty_reps += rep;

    ai::ContentPart img;
    img.type = ai::ContentPartType::IMAGE;
    ai::ContentPart txt;
    txt.type = ai::ContentPartType::TEXT;
    txt.text = sixty_reps;
    ai::ChatMessage msg;
    msg.role = R::USER;
    msg.parts = {img, txt};

    int estimate = litertlm::LiteRtLmTokenEstimator::estimateMessage(msg);
    CHECK(estimate > litertlm::LiteRtLmTokenEstimator::kSafePrefillBudget);
  }

  TEST_CASE("CMB-007: 20 reps within kSafePrefillBudget") {
    std::string rep(24, 'x');
    std::string twenty_reps;
    for (int i = 0; i < 20; ++i) twenty_reps += rep;

    ai::ContentPart img;
    img.type = ai::ContentPartType::IMAGE;
    ai::ContentPart txt;
    txt.type = ai::ContentPartType::TEXT;
    txt.text = twenty_reps;
    ai::ChatMessage msg;
    msg.role = R::USER;
    msg.parts = {img, txt};

    int estimate = litertlm::LiteRtLmTokenEstimator::estimateMessage(msg);
    CHECK(estimate <= litertlm::LiteRtLmTokenEstimator::kSafePrefillBudget);
  }

  TEST_CASE("effectiveBudget(0) returns kSafePrefillBudget") {
    CHECK(litertlm::LiteRtLmTokenEstimator::effectiveBudget(0) ==
          litertlm::LiteRtLmTokenEstimator::kSafePrefillBudget);
  }

  TEST_CASE("effectiveBudget(override) returns override when > 0") {
    CHECK(litertlm::LiteRtLmTokenEstimator::effectiveBudget(1024) == 1024);
    CHECK(litertlm::LiteRtLmTokenEstimator::effectiveBudget(100) == 100);
  }

  TEST_CASE(
      "exceedsBudget: single small message does not exceed default budget") {
    std::vector<ai::ChatMessage> history = {makeText(R::USER, "hi")};
    CHECK_FALSE(litertlm::LiteRtLmTokenEstimator::exceedsBudget(history));
  }

  TEST_CASE("exceedsBudget: history over custom budget") {
    std::vector<ai::ChatMessage> history = {makeText(R::USER, "hello world")};
    // "hello world" = 11 chars → 3 tokens + 2 overhead = 5 total; budget=4 →
    // exceeds
    CHECK(litertlm::LiteRtLmTokenEstimator::exceedsBudget(history, 4));
  }

  TEST_CASE("estimatePrefill: multi-turn history sums messages") {
    std::vector<ai::ChatMessage> history = {
        makeText(R::SYSTEM, ""),          // 2 overhead
        makeText(R::USER, "hi"),          // 2 overhead + 1 text = 3
        makeText(R::ASSISTANT, "hello"),  // 2 overhead + 2 text = 4
    };
    int expected = 2 + 3 + 4;
    CHECK(litertlm::LiteRtLmTokenEstimator::estimatePrefill(history) ==
          expected);
  }

}  // TEST_SUITE
