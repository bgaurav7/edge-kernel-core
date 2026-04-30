#include <doctest/doctest.h>

#include "LiteRtLmHistoryTracker.h"

#include <com/cortexswarm/cortexkernel/core/ChatMessage.h>
#include <com/cortexswarm/cortexkernel/core/ChatRole.h>
#include <com/cortexswarm/cortexkernel/core/ContentPart.h>
#include <com/cortexswarm/cortexkernel/core/ContentPartType.h>
#include <com/cortexswarm/cortexkernel/core/ToolResult.h>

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

// Simulates how Android SDKs construct assistant tool-call messages:
// ContentPart with TEXT type but text NOT set (null/nullopt).
ck_core::ChatMessage makeToolCallMsg(ck_core::ChatRole role) {
  ck_core::ContentPart part;
  part.type = ck_core::ContentPartType::TEXT;
  // part.text deliberately NOT set (nullopt) — matches Android SDK behavior
  ck_core::ChatMessage msg;
  msg.role = role;
  msg.parts = {part};
  return msg;
}

ck_core::ChatMessage makeToolResultMsg(const std::string& name,
                                       const std::string& result) {
  ck_core::ContentPart part;
  part.type = ck_core::ContentPartType::TEXT;
  ck_core::ChatMessage msg;
  msg.role = ck_core::ChatRole::TOOL;
  msg.parts = {part};
  ck_core::ToolResult tr;
  tr.name = name;
  tr.result = result;
  msg.tool_results = {tr};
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

  // --- Tool-calling fingerprint tests ---

  TEST_CASE("null text and empty-string text fingerprint identically") {
    // C++ responseToAssistantMessage sets text="" for tool-call turns.
    // Android SDK creates ContentPart without setting text (null/nullopt).
    // Both must produce the same fingerprint so EXTENSION works across the boundary.
    ck_lm::LiteRtLmHistoryTracker t;
    auto u1 = makeMsg(R::USER, "What is the weather?");
    auto a_empty_text = makeMsg(R::ASSISTANT, "");     // text set to ""
    auto a_null_text = makeToolCallMsg(R::ASSISTANT);  // text not set (nullopt)

    t.update({u1, a_empty_text});

    // Incoming uses the null-text variant (as Android would build it) — must EXTEND.
    auto toolResult = makeToolResultMsg("get_weather", R"({"temp":"72"})");
    auto r = t.diff({u1, a_null_text, toolResult});
    CHECK(r.kind == ck_lm::PrefixDiffKind::EXTENSION);
  }

  TEST_CASE("tool-call turn: EXTENSION into tool result") {
    ck_lm::LiteRtLmHistoryTracker t;
    auto u1 = makeMsg(R::USER, "weather?");
    auto asst = makeToolCallMsg(R::ASSISTANT);
    auto tr = makeToolResultMsg("get_weather", R"({"temp":"72"})");

    t.update({u1, asst});

    auto r = t.diff({u1, asst, tr});
    CHECK(r.kind == ck_lm::PrefixDiffKind::EXTENSION);
  }

  TEST_CASE("different tool results fingerprint differently") {
    // Two TOOL messages from different executions must not be fingerprint-equal,
    // so a history swap triggers RECREATION rather than a false EXTENSION.
    ck_lm::LiteRtLmHistoryTracker t;
    auto u1 = makeMsg(R::USER, "weather?");
    auto asst = makeToolCallMsg(R::ASSISTANT);
    auto tr1 = makeToolResultMsg("get_weather", R"({"temp":"72"})");
    auto tr2 = makeToolResultMsg("get_weather", R"({"temp":"85"})");

    t.update({u1, asst, tr1});

    // Incoming replaces tr1 with tr2 — prefix mismatch → RECREATION.
    auto u2 = makeMsg(R::USER, "and tomorrow?");
    auto r = t.diff({u1, asst, tr2, u2});
    CHECK(r.kind == ck_lm::PrefixDiffKind::RECREATION);
  }

  TEST_CASE("full tool-call round-trip: user→tool_call→tool_result→answer→user") {
    ck_lm::LiteRtLmHistoryTracker t;
    auto u1 = makeMsg(R::USER, "weather?");
    auto asst_call = makeToolCallMsg(R::ASSISTANT);
    auto tool_res = makeToolResultMsg("get_weather", R"({"temp":"72"})");
    auto asst_ans = makeMsg(R::ASSISTANT, "It's 72°F in London.");
    auto u2 = makeMsg(R::USER, "what about tomorrow?");

    // After turn 1 (model generated tool_call):
    t.update({u1, asst_call});

    // Turn 2: app sends tool result — must EXTEND.
    auto r1 = t.diff({u1, asst_call, tool_res});
    CHECK(r1.kind == ck_lm::PrefixDiffKind::EXTENSION);
    t.update({u1, asst_call, tool_res, asst_ans});

    // Turn 3: user follows up — must EXTEND.
    auto r2 = t.diff({u1, asst_call, tool_res, asst_ans, u2});
    CHECK(r2.kind == ck_lm::PrefixDiffKind::EXTENSION);
  }

}  // TEST_SUITE
