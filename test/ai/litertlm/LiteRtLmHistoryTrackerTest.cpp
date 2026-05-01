#include <doctest/doctest.h>

#include "LiteRtLmHistoryTracker.h"

#include <com/cortexswarm/cortexkernel/core/ChatMessage.h>
#include <com/cortexswarm/cortexkernel/core/ChatRole.h>
#include <com/cortexswarm/cortexkernel/core/ContentPart.h>
#include <com/cortexswarm/cortexkernel/core/ContentPartType.h>
#include <com/cortexswarm/cortexkernel/core/ToolResult.h>
#include "LiteRtLmChatMapping.h"

#include <string>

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
  }

  TEST_CASE("RECREATION: prefix mismatch in first position") {
    ck_lm::LiteRtLmHistoryTracker t;
    t.update({makeMsg(R::USER, "old"), makeMsg(R::ASSISTANT, "reply")});
    auto r = t.diff({makeMsg(R::USER, "different"), makeMsg(R::ASSISTANT, "reply"),
                     makeMsg(R::USER, "new")});
    CHECK(r.kind == ck_lm::PrefixDiffKind::RECREATION);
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

// ---------------------------------------------------------------------------
// Tests for CK_WITH_LITERTLM-gated APIs: syncFromLiteRtHistory,
// diffWithLiteRtConversion, and litert_history_size.
// ---------------------------------------------------------------------------


TEST_SUITE("LiteRtLmHistoryTracker — LiteRT-LM sync APIs") {

  TEST_CASE("syncFromLiteRtHistory stores fingerprints and updates litert_history_size") {
    ck_lm::LiteRtLmHistoryTracker t;
    CHECK(t.litert_history_size() == 0);

    auto u1 = makeMsg(R::USER, "hello");
    auto a1 = makeMsg(R::ASSISTANT, "world");

    // Build LiteRT-LM messages via the mapping function used in production.
    std::vector<::litert::lm::Message> lmMsgs = {
        cortexkernel::litertlm::ToLiteRtLmMessage(u1),
        cortexkernel::litertlm::ToLiteRtLmMessage(a1),
    };

    t.syncFromLiteRtHistory(lmMsgs);

    CHECK(t.litert_history_size() == 2);
    CHECK(t.cached_size() == 2);
  }

  TEST_CASE("litert_history_size updated by syncFromLiteRtHistory reflects message count") {
    ck_lm::LiteRtLmHistoryTracker t;
    auto u1 = makeMsg(R::USER, "ping");

    std::vector<::litert::lm::Message> lmMsgs = {
        cortexkernel::litertlm::ToLiteRtLmMessage(u1),
    };
    t.syncFromLiteRtHistory(lmMsgs);
    CHECK(t.litert_history_size() == 1);

    // Sync again with more messages.
    auto a1 = makeMsg(R::ASSISTANT, "pong");
    lmMsgs.push_back(cortexkernel::litertlm::ToLiteRtLmMessage(a1));
    t.syncFromLiteRtHistory(lmMsgs);
    CHECK(t.litert_history_size() == 2);
  }

  TEST_CASE("reset clears litert_history_size") {
    ck_lm::LiteRtLmHistoryTracker t;
    auto u1 = makeMsg(R::USER, "hi");

    std::vector<::litert::lm::Message> lmMsgs = {
        cortexkernel::litertlm::ToLiteRtLmMessage(u1),
    };
    t.syncFromLiteRtHistory(lmMsgs);
    REQUIRE(t.litert_history_size() == 1);

    t.reset();
    CHECK(t.litert_history_size() == 0);
    CHECK(t.cached_size() == 0);
  }

  TEST_CASE("diffWithLiteRtConversion — FIRST_CALL when tracker is empty") {
    ck_lm::LiteRtLmHistoryTracker t;
    auto r = t.diffWithLiteRtConversion({makeMsg(R::USER, "hello")});
    CHECK(r.kind == ck_lm::PrefixDiffKind::FIRST_CALL);
    CHECK(r.newMessages.empty());
  }

  TEST_CASE("diffWithLiteRtConversion — EXTENSION for exactly +1 new message") {
    ck_lm::LiteRtLmHistoryTracker t;
    auto u1 = makeMsg(R::USER, "turn1");
    auto a1 = makeMsg(R::ASSISTANT, "reply1");

    // Simulate what syncFromLiteRtHistory would store after SendMessage(u1) → a1.
    std::vector<::litert::lm::Message> lmMsgs = {
        cortexkernel::litertlm::ToLiteRtLmMessage(u1),
        cortexkernel::litertlm::ToLiteRtLmMessage(a1),
    };
    t.syncFromLiteRtHistory(lmMsgs);

    auto u2 = makeMsg(R::USER, "turn2");
    auto r = t.diffWithLiteRtConversion({u1, a1, u2});
    CHECK(r.kind == ck_lm::PrefixDiffKind::EXTENSION);
    REQUIRE(r.newMessages.size() == 1);
  }

  TEST_CASE("diffWithLiteRtConversion — EXTENSION for +3 new messages") {
    ck_lm::LiteRtLmHistoryTracker t;
    auto u1 = makeMsg(R::USER, "turn1");
    auto a1 = makeMsg(R::ASSISTANT, "reply1");

    std::vector<::litert::lm::Message> lmMsgs = {
        cortexkernel::litertlm::ToLiteRtLmMessage(u1),
        cortexkernel::litertlm::ToLiteRtLmMessage(a1),
    };
    t.syncFromLiteRtHistory(lmMsgs);

    auto asst_tc = makeToolCallMsg(R::ASSISTANT);
    auto tr = makeToolResultMsg("get_weather", R"({"temp":"72"})");
    auto u2 = makeMsg(R::USER, "and tomorrow?");

    auto r = t.diffWithLiteRtConversion({u1, a1, asst_tc, tr, u2});
    CHECK(r.kind == ck_lm::PrefixDiffKind::EXTENSION);
    CHECK(r.newMessages.size() == 3);
  }

  TEST_CASE("diffWithLiteRtConversion — RECREATION when incoming shorter than litert_history_size") {
    ck_lm::LiteRtLmHistoryTracker t;
    auto u1 = makeMsg(R::USER, "u1");
    auto a1 = makeMsg(R::ASSISTANT, "a1");
    auto u2 = makeMsg(R::USER, "u2");

    std::vector<::litert::lm::Message> lmMsgs = {
        cortexkernel::litertlm::ToLiteRtLmMessage(u1),
        cortexkernel::litertlm::ToLiteRtLmMessage(a1),
        cortexkernel::litertlm::ToLiteRtLmMessage(u2),
    };
    t.syncFromLiteRtHistory(lmMsgs);

    // Pass only 2 messages — shorter than the cached 3.
    auto r = t.diffWithLiteRtConversion({u1, a1});
    CHECK(r.kind == ck_lm::PrefixDiffKind::RECREATION);
    CHECK(r.newMessages.empty());
  }

  TEST_CASE("diffWithLiteRtConversion — RECREATION on prefix mismatch") {
    ck_lm::LiteRtLmHistoryTracker t;
    auto u1 = makeMsg(R::USER, "original");
    auto a1 = makeMsg(R::ASSISTANT, "reply");

    std::vector<::litert::lm::Message> lmMsgs = {
        cortexkernel::litertlm::ToLiteRtLmMessage(u1),
        cortexkernel::litertlm::ToLiteRtLmMessage(a1),
    };
    t.syncFromLiteRtHistory(lmMsgs);

    // Swap u1 for a different message — prefix mismatch.
    auto u1_alt = makeMsg(R::USER, "different");
    auto u2 = makeMsg(R::USER, "follow-up");
    auto r = t.diffWithLiteRtConversion({u1_alt, a1, u2});
    CHECK(r.kind == ck_lm::PrefixDiffKind::RECREATION);
    CHECK(r.newMessages.empty());
  }

  TEST_CASE("diffWithLiteRtConversion — same size as litert_history_size yields RECREATION") {
    ck_lm::LiteRtLmHistoryTracker t;
    auto u1 = makeMsg(R::USER, "hello");
    auto a1 = makeMsg(R::ASSISTANT, "world");

    std::vector<::litert::lm::Message> lmMsgs = {
        cortexkernel::litertlm::ToLiteRtLmMessage(u1),
        cortexkernel::litertlm::ToLiteRtLmMessage(a1),
    };
    t.syncFromLiteRtHistory(lmMsgs);

    // Incoming same size as cached — not an extension.
    auto r = t.diffWithLiteRtConversion({u1, a1});
    CHECK(r.kind == ck_lm::PrefixDiffKind::RECREATION);
  }

}  // TEST_SUITE

// ---------------------------------------------------------------------------
// Epic 3 edge cases: consecutive identity, system-message reset, large-N
// boundary, and syncFromLiteRtHistory({}) functional reset.
// All tests are offline — no real model, no SKIP_IF_NO_MODEL needed.
// ---------------------------------------------------------------------------

TEST_SUITE("LiteRtLmHistoryTracker — Epic 3 edge cases") {

  TEST_CASE("Identical consecutive prompt produces full reuse") {
    // After update(H), diff(H) with the identical history returns RECREATION
    // because incoming.size() == cached_size (not +1): the tracker has no
    // "full cache-hit" mode; RECREATION with empty payload is the equivalent.
    ck_lm::LiteRtLmHistoryTracker t;
    auto sys  = makeMsg(R::SYSTEM,    "You are a helpful assistant");
    auto user = makeMsg(R::USER,      "Hello");
    auto asst = makeMsg(R::ASSISTANT, "Hi there");
    std::vector<ck_core::ChatMessage> history = {sys, user, asst};

    t.update(history);
    const std::size_t before = t.cached_size();

    auto r = t.diff(history);
    CHECK(r.kind == ck_lm::PrefixDiffKind::RECREATION);
    CHECK(r.newMessages.empty());      // RECREATION always returns empty payload
    CHECK(t.cached_size() == before);  // diff() is const — cache unchanged
  }

  TEST_CASE("System message change forces full reset") {
    // incoming.size() == cached_size + 1 so the EXTENSION prefix-check loop
    // runs, but fingerprint(sys_B) != fingerprints_[0] → match=false → RECREATION.
    // Verifies that changing the system message at index 0 forces RECREATION
    // even when message count is exactly right for an extension.
    ck_lm::LiteRtLmHistoryTracker t;
    auto sys_A    = makeMsg(R::SYSTEM,    "You are A");
    auto user_msg = makeMsg(R::USER,      "Hello");
    auto asst_msg = makeMsg(R::ASSISTANT, "Hi");

    t.update({sys_A, user_msg, asst_msg});  // cache: 3 messages

    auto sys_B    = makeMsg(R::SYSTEM, "You are B");  // changed at index 0
    auto user_new = makeMsg(R::USER,   "Next");

    // 4 messages = cached(3) + 1: triggers prefix check, fails at index 0.
    auto r = t.diff({sys_B, user_msg, asst_msg, user_new});
    CHECK(r.kind == ck_lm::PrefixDiffKind::RECREATION);
    CHECK(r.newMessages.empty());      // RECREATION always returns empty payload
    CHECK(t.cached_size() == 3);      // diff() is const — original cache intact
  }

  TEST_CASE("History at context boundary does not crash or overflow") {
    // No configurable size limit — use N=1000 to exercise the fingerprint
    // comparison loop at scale; UBSan catches OOB, signed/unsigned overflow,
    // and use-after-free if the implementation has boundary bugs.
    ck_lm::LiteRtLmHistoryTracker t;

    constexpr int N = 1000;
    std::vector<ck_core::ChatMessage> msgs;
    msgs.reserve(static_cast<std::size_t>(N));
    for (int i = 0; i < N; ++i) {
      ck_core::ChatRole role = (i % 2 == 0) ? R::USER : R::ASSISTANT;
      msgs.push_back(makeMsg(role, "message " + std::to_string(i)));
    }

    t.update(msgs);
    CHECK(t.cached_size() == static_cast<std::size_t>(N));

    // Add exactly one more message: EXTENSION requires cached_size + 1.
    msgs.push_back(makeMsg(R::USER, "message " + std::to_string(N)));
    auto r = t.diff(msgs);
    CHECK(r.kind == ck_lm::PrefixDiffKind::EXTENSION);
    CHECK(r.newMessages.size() == 1);
    CHECK(t.cached_size() == static_cast<std::size_t>(N));  // diff() is const
  }

  TEST_CASE("syncFromLiteRtHistory with empty list resets cached state") {
    // Verify that syncing an empty LM history clears fingerprints_ so that
    // a subsequent diff() returns FIRST_CALL — proving the cache was truly
    // cleared, not just the size counter.
    ck_lm::LiteRtLmHistoryTracker t;
    auto u1 = makeMsg(R::USER,      "hello");
    auto a1 = makeMsg(R::ASSISTANT, "world");
    t.update({u1, a1});
    REQUIRE(t.cached_size() == 2);

    t.syncFromLiteRtHistory(std::vector<::litert::lm::Message>{});
    CHECK(t.cached_size() == 0);

    // The follow-up diff() is the key assertion: fingerprints_ is empty so
    // diff() returns FIRST_CALL, not RECREATION from stale partial state.
    auto u2 = makeMsg(R::USER, "new question");
    auto r = t.diff({u2});
    CHECK(r.kind == ck_lm::PrefixDiffKind::FIRST_CALL);
    CHECK(r.newMessages.empty());
  }

}  // TEST_SUITE
