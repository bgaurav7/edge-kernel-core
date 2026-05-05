#include <doctest/doctest.h>

#include "LiteRtLmHistoryTruncator.h"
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

using R = ck_core::ChatRole;

ck_core::ChatMessage makeText(ck_core::ChatRole role, const std::string& text) {
  ck_core::ContentPart part;
  part.type = ck_core::ContentPartType::TEXT;
  part.text = text;
  ck_core::ChatMessage msg;
  msg.role = role;
  msg.parts = {part};
  return msg;
}

ck_core::ChatMessage makeImage(ck_core::ChatRole role, const std::string& text = "") {
  ck_core::ContentPart img;
  img.type = ck_core::ContentPartType::IMAGE;
  ck_core::ChatMessage msg;
  msg.role = role;
  if (text.empty()) {
    msg.parts = {img};
  } else {
    ck_core::ContentPart txt;
    txt.type = ck_core::ContentPartType::TEXT;
    txt.text = text;
    msg.parts = {img, txt};
  }
  return msg;
}

ck_core::ChatMessage makeSystem(const std::string& text) {
  return makeText(R::SYSTEM, text);
}

// Build a text message with token cost >= min_tokens.
ck_core::ChatMessage makeCostlyText(ck_core::ChatRole role, int min_tokens) {
  // Each char group of 4 = 1 token; overhead = 2. So text_tokens = min_tokens - 2.
  int text_tokens = min_tokens > 2 ? min_tokens - 2 : 1;
  std::string text(static_cast<std::size_t>(text_tokens * 4), 'x');
  return makeText(role, text);
}

}  // namespace

TEST_SUITE("LiteRtLmHistoryTruncator — truncateMiddle") {

  TEST_CASE("within budget: no truncation") {
    std::vector<ck_core::ChatMessage> history = {
        makeText(R::USER, "hi"),
        makeText(R::ASSISTANT, "hello"),
    };
    int budget = 1000;
    auto result = ck_lm::LiteRtLmHistoryTruncator::truncateMiddle(history, budget);
    CHECK(result.history.size() == 2);
    CHECK(result.droppedTurns == 0);
    CHECK_FALSE(result.wasTruncated);
    CHECK(result.estimatedTokens <= budget);
  }

  TEST_CASE("system message always preserved") {
    auto sys = makeSystem("You are helpful.");
    std::vector<ck_core::ChatMessage> history;
    history.push_back(sys);
    // Fill with turns that exceed budget when combined.
    for (int i = 0; i < 10; ++i) {
      history.push_back(makeCostlyText(R::USER, 50));
      history.push_back(makeCostlyText(R::ASSISTANT, 50));
    }

    int budget = 100;
    auto result = ck_lm::LiteRtLmHistoryTruncator::truncateMiddle(history, budget);

    // System message must be first in result.
    REQUIRE_FALSE(result.history.empty());
    CHECK(result.history.front().role == R::SYSTEM);
    CHECK(result.wasTruncated);
  }

  TEST_CASE("image turns dropped before text turns") {
    // 3 turns: img turn (258 tokens), 2 text turns (cheap).
    // Budget forces exactly one turn to be dropped.
    auto img_turn = makeImage(R::USER);
    auto text_u = makeCostlyText(R::USER, 10);
    auto text_a = makeCostlyText(R::ASSISTANT, 10);

    int img_cost = ck_lm::LiteRtLmTokenEstimator::estimateMessage(img_turn);
    int txt_cost = ck_lm::LiteRtLmTokenEstimator::estimateMessage(text_u) +
                   ck_lm::LiteRtLmTokenEstimator::estimateMessage(text_a);
    int total = img_cost + txt_cost;

    // Budget: just below total but above text-only cost → forces drop of img turn.
    int budget = total - 1;
    REQUIRE(budget > txt_cost);

    std::vector<ck_core::ChatMessage> history = {img_turn, text_u, text_a};
    auto result = ck_lm::LiteRtLmHistoryTruncator::truncateMiddle(history, budget);

    CHECK(result.wasTruncated);
    // Image turn should be dropped, text turns preserved.
    for (const auto& msg : result.history) {
      CHECK_FALSE(ck_lm::LiteRtLmHistoryTruncator::containsImage(msg));
    }
  }

  TEST_CASE("result fits within budget after truncation") {
    std::vector<ck_core::ChatMessage> history;
    for (int i = 0; i < 20; ++i) {
      history.push_back(makeCostlyText(R::USER, 30));
      history.push_back(makeCostlyText(R::ASSISTANT, 30));
    }

    int budget = 200;
    auto result = ck_lm::LiteRtLmHistoryTruncator::truncateMiddle(history, budget);

    CHECK(result.estimatedTokens <= budget);
    CHECK(result.wasTruncated);
  }

  TEST_CASE("droppedTurns count is accurate") {
    auto sys = makeSystem("sys");
    // 4 non-system turns each costing ~50 tokens; budget fits only 2.
    std::vector<ck_core::ChatMessage> history = {
        sys,
        makeCostlyText(R::USER, 50),
        makeCostlyText(R::ASSISTANT, 50),
        makeCostlyText(R::USER, 50),
        makeCostlyText(R::ASSISTANT, 50),
    };

    int sys_cost = ck_lm::LiteRtLmTokenEstimator::estimateMessage(sys);
    // Budget: system + exactly 2 turn costs.
    int turn_cost = ck_lm::LiteRtLmTokenEstimator::estimateMessage(history[1]) +
                    ck_lm::LiteRtLmTokenEstimator::estimateMessage(history[2]);
    int budget = sys_cost + turn_cost;

    auto result = ck_lm::LiteRtLmHistoryTruncator::truncateMiddle(history, budget);

    CHECK(result.droppedTurns == 2);  // oldest 2 non-system turns dropped
    CHECK(result.wasTruncated);
  }

  TEST_CASE("last turn always preserved") {
    // Even with a tiny budget, the last turn must survive.
    auto u = makeCostlyText(R::USER, 200);
    std::vector<ck_core::ChatMessage> history = {u};

    int budget = 5;  // far below message cost
    auto result = ck_lm::LiteRtLmHistoryTruncator::truncateMiddle(history, budget);

    REQUIRE_FALSE(result.history.empty());
    CHECK(result.history.back().role == R::USER);
  }

  TEST_CASE("empty history: no crash, returns empty") {
    auto result = ck_lm::LiteRtLmHistoryTruncator::truncateMiddle({}, 100);
    CHECK(result.history.empty());
    CHECK(result.droppedTurns == 0);
    CHECK_FALSE(result.wasTruncated);
  }

  TEST_CASE("single message within budget: no truncation") {
    std::vector<ck_core::ChatMessage> history = {makeText(R::USER, "hello")};
    auto result = ck_lm::LiteRtLmHistoryTruncator::truncateMiddle(history, 1000);
    CHECK(result.history.size() == 1);
    CHECK_FALSE(result.wasTruncated);
  }

}  // TEST_SUITE


TEST_SUITE("LiteRtLmHistoryTruncator — rollingWindow") {

  TEST_CASE("within budget: history unchanged, wasTruncated=false") {
    std::vector<ck_core::ChatMessage> history = {
        makeText(R::USER, "hi"),
        makeText(R::ASSISTANT, "hello"),
    };
    auto result = ck_lm::LiteRtLmHistoryTruncator::rollingWindow(history, 1000);
    CHECK(result.history.size() == 2);
    CHECK_FALSE(result.wasTruncated);
  }

  TEST_CASE("over budget: fits result within budget") {
    std::vector<ck_core::ChatMessage> history;
    for (int i = 0; i < 10; ++i) {
      history.push_back(makeCostlyText(R::USER, 50));
      history.push_back(makeCostlyText(R::ASSISTANT, 50));
    }

    int budget = 200;
    auto result = ck_lm::LiteRtLmHistoryTruncator::rollingWindow(history, budget);

    CHECK(result.estimatedTokens <= budget);
    CHECK(result.wasTruncated);
    CHECK(result.droppedTurns > 0);
  }

}  // TEST_SUITE


TEST_SUITE("LiteRtLmHistoryTruncator — containsImage") {

  TEST_CASE("text message → false") {
    CHECK_FALSE(ck_lm::LiteRtLmHistoryTruncator::containsImage(makeText(R::USER, "hi")));
  }

  TEST_CASE("image message → true") {
    CHECK(ck_lm::LiteRtLmHistoryTruncator::containsImage(makeImage(R::USER)));
  }

  TEST_CASE("image+text message → true") {
    CHECK(ck_lm::LiteRtLmHistoryTruncator::containsImage(makeImage(R::USER, "describe")));
  }

}  // TEST_SUITE
