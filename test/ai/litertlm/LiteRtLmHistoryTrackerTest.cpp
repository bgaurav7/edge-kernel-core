#include <doctest/doctest.h>

#include "LiteRtLmHistoryTracker.h"

#include <com/cortexswarm/cortexkernel/core/ChatMessage.h>
#include <com/cortexswarm/cortexkernel/core/ChatRole.h>
#include <com/cortexswarm/cortexkernel/core/ContentPart.h>
#include <com/cortexswarm/cortexkernel/core/ContentPartType.h>

namespace ck_core = com::cortexswarm::cortexkernel::core;
namespace ck_lm = cortexkernel::litertlm;

namespace {

ck_core::ChatMessage makeMsg(ck_core::ChatRole role, const std::string& text) {
  ck_core::ContentPart part;
  part.type = ck_core::ContentPartType::TEXT;
  part.text = text;
  ck_core::ChatMessage msg;
  msg.role = role;
  msg.parts = {part};
  return msg;
}

using R = ck_core::ChatRole;

}  // namespace

TEST_SUITE("LiteRtLmHistoryTracker") {

  TEST_CASE("fresh tracker: any history → FIRST_CALL") {
    ck_lm::LiteRtLmHistoryTracker t;
    auto r = t.diff({makeMsg(R::USER, "hi")});
    CHECK(r.kind == ck_lm::PrefixDiffKind::FIRST_CALL);
    CHECK(r.newMessages.empty());
    CHECK(r.replayHistory.empty());
  }

  TEST_CASE("FIRST_CALL: replayHistory = history[0..n-2]") {
    ck_lm::LiteRtLmHistoryTracker t;
    auto r = t.diff({makeMsg(R::SYSTEM, "sys"), makeMsg(R::USER, "u1")});
    CHECK(r.kind == ck_lm::PrefixDiffKind::FIRST_CALL);
    REQUIRE(r.replayHistory.size() == 1);
    CHECK(r.replayHistory[0].role == R::SYSTEM);
  }

  TEST_CASE("after update: same single-message history → RECREATION (no extension)") {
    ck_lm::LiteRtLmHistoryTracker t;
    std::vector<ck_core::ChatMessage> h1 = {makeMsg(R::USER, "hi"),
                                            makeMsg(R::ASSISTANT, "hello")};
    t.update(h1);
    // Same size as cached → not an extension (EXTENSION requires exactly +1 new msg)
    auto r = t.diff(h1);
    CHECK(r.kind == ck_lm::PrefixDiffKind::RECREATION);
  }

  TEST_CASE("EXTENSION: one new USER message beyond cached prefix") {
    ck_lm::LiteRtLmHistoryTracker t;
    auto sys = makeMsg(R::SYSTEM, "sys");
    auto u1 = makeMsg(R::USER, "u1");
    auto a1 = makeMsg(R::ASSISTANT, "a1");
    auto u2 = makeMsg(R::USER, "u2");

    t.update({sys, u1, a1});

    auto r = t.diff({sys, u1, a1, u2});
    CHECK(r.kind == ck_lm::PrefixDiffKind::EXTENSION);
    REQUIRE(r.newMessages.size() == 1);
    CHECK(r.newMessages[0].role == R::USER);
    CHECK(r.replayHistory.empty());
  }

  TEST_CASE("EXTENSION: newMessages contains exactly the appended message") {
    ck_lm::LiteRtLmHistoryTracker t;
    auto u1 = makeMsg(R::USER, "first");
    auto a1 = makeMsg(R::ASSISTANT, "reply");
    auto u2 = makeMsg(R::USER, "follow-up");

    t.update({u1, a1});

    auto r = t.diff({u1, a1, u2});
    REQUIRE(r.newMessages.size() == 1);
    CHECK(r.newMessages[0].parts[0].text.value_or("") == "follow-up");
  }

  TEST_CASE("RECREATION: prefix mismatch in first position") {
    ck_lm::LiteRtLmHistoryTracker t;
    t.update({makeMsg(R::USER, "old"), makeMsg(R::ASSISTANT, "reply")});
    auto r = t.diff({makeMsg(R::USER, "different"), makeMsg(R::ASSISTANT, "reply"),
                     makeMsg(R::USER, "new")});
    CHECK(r.kind == ck_lm::PrefixDiffKind::RECREATION);
    REQUIRE(r.replayHistory.size() == 2);
  }

  TEST_CASE("RECREATION: prefix mismatch mid-history") {
    ck_lm::LiteRtLmHistoryTracker t;
    auto u1 = makeMsg(R::USER, "u1");
    auto a1 = makeMsg(R::ASSISTANT, "a1");
    auto a1_alt = makeMsg(R::ASSISTANT, "different");
    auto u2 = makeMsg(R::USER, "u2");

    t.update({u1, a1});

    auto r = t.diff({u1, a1_alt, u2});
    CHECK(r.kind == ck_lm::PrefixDiffKind::RECREATION);
  }

  TEST_CASE("RECREATION: two new messages → not EXTENSION") {
    ck_lm::LiteRtLmHistoryTracker t;
    auto u1 = makeMsg(R::USER, "u1");
    auto a1 = makeMsg(R::ASSISTANT, "a1");
    auto u2 = makeMsg(R::USER, "u2");
    auto a2 = makeMsg(R::ASSISTANT, "a2");

    t.update({u1, a1});

    // incoming has 2 new messages beyond cached (u2, a2) → RECREATION
    auto r = t.diff({u1, a1, u2, a2});
    CHECK(r.kind == ck_lm::PrefixDiffKind::RECREATION);
  }

  TEST_CASE("reset clears cache → FIRST_CALL again") {
    ck_lm::LiteRtLmHistoryTracker t;
    t.update({makeMsg(R::USER, "u1"), makeMsg(R::ASSISTANT, "a1")});
    t.reset();
    CHECK(t.cached_size() == 0);
    auto r = t.diff({makeMsg(R::USER, "new")});
    CHECK(r.kind == ck_lm::PrefixDiffKind::FIRST_CALL);
  }

  TEST_CASE("cached_size reflects update") {
    ck_lm::LiteRtLmHistoryTracker t;
    CHECK(t.cached_size() == 0);
    t.update({makeMsg(R::USER, "u1"), makeMsg(R::ASSISTANT, "a1"),
              makeMsg(R::USER, "u2"), makeMsg(R::ASSISTANT, "a2")});
    CHECK(t.cached_size() == 4);
  }

  TEST_CASE("RECREATION: incoming shorter than cached") {
    ck_lm::LiteRtLmHistoryTracker t;
    t.update({makeMsg(R::USER, "u1"), makeMsg(R::ASSISTANT, "a1"),
              makeMsg(R::USER, "u2"), makeMsg(R::ASSISTANT, "a2")});
    // Pass only 3 messages — incoming is shorter than cached (4), not +1
    auto r = t.diff({makeMsg(R::USER, "u1"), makeMsg(R::ASSISTANT, "a1"),
                     makeMsg(R::USER, "u2")});
    CHECK(r.kind == ck_lm::PrefixDiffKind::RECREATION);
  }

  TEST_CASE("multi-turn extension chain") {
    ck_lm::LiteRtLmHistoryTracker t;
    auto u1 = makeMsg(R::USER, "turn1");
    auto a1 = makeMsg(R::ASSISTANT, "resp1");
    auto u2 = makeMsg(R::USER, "turn2");
    auto a2 = makeMsg(R::ASSISTANT, "resp2");
    auto u3 = makeMsg(R::USER, "turn3");

    // Simulate three successive round-trips
    t.update({u1, a1});

    auto r2 = t.diff({u1, a1, u2});
    CHECK(r2.kind == ck_lm::PrefixDiffKind::EXTENSION);
    t.update({u1, a1, u2, a2});

    auto r3 = t.diff({u1, a1, u2, a2, u3});
    CHECK(r3.kind == ck_lm::PrefixDiffKind::EXTENSION);
    REQUIRE(r3.newMessages.size() == 1);
    CHECK(r3.newMessages[0].parts[0].text.value_or("") == "turn3");
  }

}  // TEST_SUITE
