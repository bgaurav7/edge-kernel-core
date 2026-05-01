// Contract tests for TextGenerationConnector
// Tests C.8-C.11
//
// C.8, C.11 — offline (no model file required)
// C.9, C.10 — require LITERT_MODEL_PATH (skipped when absent)
// RUN UNDER: make test (with LITERT_MODEL_PATH set for model-dependent cases)

#include <doctest/doctest.h>
#include "testutil/ConnectorTestFixture.h"
#include "testutil/FakeStreamingListener.h"
#include "testutil/ModelGuard.h"

#include "LiteRtLmTextGeneration.h"

#include <com/cortexswarm/cortexkernel/core/ExecutionSettings.h>

#include <chrono>
#include <memory>
#include <string>

#ifdef CK_WITH_LITERTLM

namespace {

namespace ck_core = com::cortexswarm::cortexkernel::core;

}  // namespace

TEST_SUITE("TextGenerationConnector contract") {

  // C.8 — offline: empty prompt must fire on_error synchronously before pool access.
  // run_generation_streaming() has pre-pool empty-string validation.
  // run_generation() (blocking) has no such guard — streaming is the canonical
  // contract path for this invariant.
  TEST_CASE("C.8: empty prompt returns error") {
    auto connector = TestUtil::makeTextConnector("test-model");
    auto listener = std::make_shared<TestUtil::CountingStreamingListener>();
    connector->run_generation_streaming("", ck_core::ExecutionSettings{}, listener);
    // Fires synchronously — no wait needed.
    CHECK(listener->error_count.load() == 1);
    CHECK(listener->complete_count.load() == 0);
    CHECK(!listener->last_error.empty());
  }

  // C.9 — real model: valid prompt produces non-empty text result.
  TEST_CASE("C.9: valid prompt returns non-empty result") {
    SKIP_IF_NO_MODEL();
    auto connector = TestUtil::makeTextConnector("gemma-4-E2B-it");
    auto result = connector->run_generation("The sky is", ck_core::ExecutionSettings{});
    CHECK(result.metadata.count("error") == 0);
    CHECK(!result.text.empty());
  }

  // C.10 — real model: streaming output matches blocking output under greedy settings.
  // temperature=0.0f + max_tokens=64 gives deterministic output matching test 6.6 pattern.
  // NOTE: temperature=0 is required — do not remove it or the test becomes flaky.
  TEST_CASE("C.10: streaming output matches blocking output") {
    SKIP_IF_NO_MODEL();

    ck_core::ExecutionSettings exec;
    exec.temperature = 0.0f;
    exec.max_tokens = 64;

    const std::string prompt = "The sky is";

    // Blocking result — first call.
    auto connector = TestUtil::makeTextConnector("gemma-4-E2B-it");
    auto blocking = connector->run_generation(prompt, exec);
    REQUIRE(blocking.metadata.count("error") == 0);
    REQUIRE(!blocking.text.empty());

    // Streaming result — second call on same connector.
    auto listener = std::make_shared<TestUtil::CountingStreamingListener>();
    connector->run_generation_streaming(prompt, exec, listener);
    auto terminated = listener->waitForTerminal(std::chrono::seconds{120});
    REQUIRE(terminated);
    REQUIRE(listener->complete_count.load() == 1);
    CHECK(listener->error_count.load() == 0);
    CHECK(!listener->concatenated().empty());

    // Direct equality matches project pattern from TextGenerationIntegrationTest.cpp test 6.6.
    CHECK(listener->concatenated() == blocking.text);
  }

  // C.11 — offline: fetch_model_id returns the configured non-empty string.
  // fetch_model_id() reads config_.modelId — no model file access.
  TEST_CASE("C.11: fetch_model_id returns non-empty string") {
    auto connector = TestUtil::makeTextConnector("stable-test-id");
    const auto id = connector->fetch_model_id();
    CHECK(!id.empty());
    CHECK(id == "stable-test-id");
  }

}  // TEST_SUITE

#endif  // CK_WITH_LITERTLM
