// Contract tests for TextGenerationConnector
// Tests C.8-C.13
//
// C.8, C.11, C.12, C.13 — offline (no model file required)
// C.9, C.10 — require LITERT_MODEL_PATH (skipped when absent)
// RUN UNDER: make test (with LITERT_MODEL_PATH set for model-dependent cases)

#include <doctest/doctest.h>
#include "testutil/ConnectorTestFixture.h"
#include "testutil/FakeStreamingListener.h"
#include "testutil/ModelGuard.h"

#include <com/cortexswarm/cortexkernel/ai/litertlm/LiteRtLmAccelerator.h>
#include <com/cortexswarm/cortexkernel/ai/litertlm/LiteRtLmSettings.h>
#include <com/cortexswarm/cortexkernel/ai/litertlm/LiteRtLmTextGeneration.h>
#include <com/cortexswarm/cortexkernel/core/ExecutionSettings.h>
#include <com/cortexswarm/cortexkernel/core/FinishReason.h>

#include <chrono>
#include <memory>
#include <string>

#ifdef CK_WITH_LITERTLM

namespace {

namespace ck_core = com::cortexswarm::cortexkernel::core;
namespace ck_ai   = com::cortexswarm::cortexkernel::ai::litertlm;

static ck_ai::LiteRtLmSettings offlineSettings() {
  ck_ai::LiteRtLmSettings s;
  s.model_path  = "/fake/model.task";
  s.accelerator = ck_ai::LiteRtLmAccelerator::CPU;
  return s;
}

}  // namespace

TEST_SUITE("TextGenerationConnector contract") {

  // C.8 — offline: empty prompt must fire on_error synchronously before pool access.
  // run_generation_streaming() fires on_error synchronously for empty prompt
  // before spawning any thread, so pool is never accessed.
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
    auto connector = TestUtil::makeTextConnector(TestUtil::testModelId());
    auto result = connector->run_generation("The sky is", ck_core::ExecutionSettings{});
    INFO("C.9 actual LLM output: '", result.text, "'");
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

  // C.12 — offline: run_generation returns error InferenceResult when engine fails to load.
  // Uses a non-existent model path so acquireLease() fails; verifies correct error shape
  // and that a second call also fails cleanly (pool not stuck).
  TEST_CASE("C.12: run_generation returns error result on engine load failure") {
    auto connector = ck_ai::LiteRtLmTextGeneration::make("test-model", offlineSettings());
    REQUIRE(connector != nullptr);

    auto result1 = connector->run_generation("Hello", ck_core::ExecutionSettings{});
    CHECK(result1.finish_reason == ck_core::FinishReason::OTHER);
    CHECK(result1.metadata.count("error") > 0);
    CHECK(result1.text.empty());

    // Second call: pool not stuck — also fails cleanly.
    auto result2 = connector->run_generation("Hello", ck_core::ExecutionSettings{});
    CHECK(result2.finish_reason == ck_core::FinishReason::OTHER);
    CHECK(result2.metadata.count("error") > 0);
  }

  // C.13 — offline: run_generation_streaming fires exactly one terminal event on
  // engine load failure, and the test does not hang.
  TEST_CASE("C.13: streaming fires exactly one terminal event on engine load failure") {
    auto connector = ck_ai::LiteRtLmTextGeneration::make("test-model", offlineSettings());
    REQUIRE(connector != nullptr);

    auto listener = std::make_shared<TestUtil::CountingStreamingListener>();
    connector->run_generation_streaming(
        "Hello", ck_core::ExecutionSettings{}, listener);

    bool signalled = listener->waitForTerminal(std::chrono::seconds{10});
    REQUIRE(signalled);  // no hang within 10 s

    CHECK(listener->error_count.load() == 1);
    CHECK(listener->complete_count.load() == 0);
    CHECK(listener->error_count.load() + listener->complete_count.load() == 1);
  }

}  // TEST_SUITE

#endif  // CK_WITH_LITERTLM
