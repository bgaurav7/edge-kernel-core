// Contract tests for ChatCompletionConnector
// Verifies any ChatCompletionConnector implementation honours
// the core IDL contract.
// Currently runs against LiteRTLM only.
// When LlamaCpp arrives: add a makeConnector() overload in ConnectorTestFixture.h
// and extend these tests to cover both backends.
//
// C.1, C.6, C.7 — offline (no model file required)
// C.2, C.3, C.4, C.5 — require LITERT_MODEL_PATH (skipped when absent)
// RUN UNDER: make test (with LITERT_MODEL_PATH set for model-dependent cases)

#include <doctest/doctest.h>
#include "testutil/ConnectorTestFixture.h"
#include "testutil/FakeStreamingListener.h"
#include "testutil/ModelGuard.h"

#include "LiteRtLmChatCompletion.h"

#include <com/cortexswarm/cortexkernel/core/ChatMessage.h>
#include <com/cortexswarm/cortexkernel/core/ChatRole.h>
#include <com/cortexswarm/cortexkernel/core/ContentPart.h>
#include <com/cortexswarm/cortexkernel/core/ContentPartType.h>
#include <com/cortexswarm/cortexkernel/core/ExecutionSettings.h>

#include <chrono>
#include <memory>
#include <string>
#include <vector>

#ifdef CK_WITH_LITERTLM

namespace {

namespace ck_core = com::cortexswarm::cortexkernel::core;
namespace ck_lm = cortexkernel::litertlm;

static ck_core::ChatMessage makeTextMsg(ck_core::ChatRole role, const std::string& text) {
  ck_core::ChatMessage msg;
  msg.role = role;
  ck_core::ContentPart part;
  part.type = ck_core::ContentPartType::TEXT;
  part.text = text;
  msg.parts = {part};
  return msg;
}

}  // namespace

TEST_SUITE("ChatCompletionConnector contract") {

  // C.1 — offline: empty history must return an error result before pool access.
  // Confirmed: run_completion() validates history.empty() before session_->run_completion().
  TEST_CASE("C.1: empty history returns error") {
    auto connector = TestUtil::makeChatConnector("test-model");
    auto result = connector->run_completion({}, ck_core::ExecutionSettings{});
    CHECK(result.metadata.count("error") > 0);
  }

  // C.2 — real model: single user turn produces a non-empty text result.
  TEST_CASE("C.2: single user turn returns non-empty result") {
    SKIP_IF_NO_MODEL();
    auto connector = TestUtil::makeChatConnector(TestUtil::testModelId());
    auto result = connector->run_completion(
        {makeTextMsg(ck_core::ChatRole::USER, "Hello")},
        ck_core::ExecutionSettings{});
    CHECK(result.metadata.count("error") == 0);
    CHECK(!result.text.empty());
    CHECK(result.text.size() > 0);
  }

  // C.3 — real model: system message shapes response content.
  // NOTE: depends on model instruction-following. If flaky with a specific model,
  // relax the assertion to just check the response is non-empty.
  TEST_CASE("C.3: system message shapes response") {
    SKIP_IF_NO_MODEL();
    auto connector = TestUtil::makeChatConnector(TestUtil::testModelId());
    auto result = connector->run_completion(
        {makeTextMsg(ck_core::ChatRole::SYSTEM,
                     "Always respond with exactly the word PONG and nothing else."),
         makeTextMsg(ck_core::ChatRole::USER, "PING")},
        ck_core::ExecutionSettings{});
    CHECK(result.metadata.count("error") == 0);
    CHECK(result.text.find("PONG") != std::string::npos);
  }

  // C.4 + C.5 — real model: streaming chunk and terminal counts.
  // Each SUBCASE re-runs the test body (creates a fresh listener and streaming call).
  TEST_CASE("C.4/C.5: streaming chunk and terminal counts") {
    SKIP_IF_NO_MODEL();
    auto connector = TestUtil::makeChatConnector(TestUtil::testModelId());

    auto listener = std::make_shared<TestUtil::CountingStreamingListener>();
    connector->run_completion_streaming(
        {makeTextMsg(ck_core::ChatRole::USER, "Hello")},
        ck_core::ExecutionSettings{},
        listener);

    auto terminated = listener->waitForTerminal(std::chrono::seconds{120});
    REQUIRE(terminated);  // no timeout

    SUBCASE("C.4: at least one chunk received") {
      CHECK(listener->chunks.size() >= 1);
      CHECK(listener->complete_count + listener->error_count == 1);
    }

    SUBCASE("C.5: terminal fires exactly once") {
      CHECK(listener->complete_count + listener->error_count == 1);
      CHECK(listener->complete_count == 1);
      CHECK(listener->error_count == 0);
    }
  }

  // C.6 — offline: fetch_model_id returns the configured id stably.
  // fetch_model_id() reads config_.modelId — no model file access.
  TEST_CASE("C.6: fetch_model_id returns stable non-empty string") {
    auto connector = TestUtil::makeChatConnector("stable-test-id");
    const auto id1 = connector->fetch_model_id();
    const auto id2 = connector->fetch_model_id();
    CHECK(!id1.empty());
    CHECK(id1.size() > 0);
    CHECK(id1 == id2);
    CHECK(id1 == "stable-test-id");
  }

  // C.7 — offline: error result for empty history has a non-empty message field.
  // Validation fires before pool access — model file not required.
  TEST_CASE("C.7: error result has non-empty message field") {
    auto connector = TestUtil::makeChatConnector("test-model");
    auto result = connector->run_completion({}, ck_core::ExecutionSettings{});
    REQUIRE(result.metadata.count("error") > 0);
    const auto msg = result.metadata.at("error");
    CHECK(!msg.empty());
  }

}  // TEST_SUITE

#endif  // CK_WITH_LITERTLM
