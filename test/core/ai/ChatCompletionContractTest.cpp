// Contract tests for ChatCompletionConnector
// Verifies any ChatCompletionConnector implementation honours
// the core IDL contract.
// Currently runs against LiteRTLM only.
// When LlamaCpp arrives: add a makeConnector() overload in ConnectorTestFixture.h
// and extend these tests to cover both backends.
//
// C.1, C.6, C.7, C.8, C.9, C.10 — offline (no model file required)
// C.2, C.3, C.4, C.5 — require LITERT_MODEL_PATH (skipped when absent)
// RUN UNDER: make test (with LITERT_MODEL_PATH set for model-dependent cases)

#include <doctest/doctest.h>
#include "testutil/ConnectorTestFixture.h"
#include "testutil/FakeStreamingListener.h"
#include "testutil/ModelGuard.h"

#include <com/cortexswarm/cortexkernel/ai/litertlm/LiteRtLmAccelerator.h>
#include <com/cortexswarm/cortexkernel/ai/litertlm/LiteRtLmChatCompletion.h>
#include <com/cortexswarm/cortexkernel/ai/litertlm/LiteRtLmSettings.h>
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
namespace ck_ai   = com::cortexswarm::cortexkernel::ai::litertlm;

static ck_core::ChatMessage makeTextMsg(ck_core::ChatRole role, const std::string& text) {
  ck_core::ChatMessage msg;
  msg.role = role;
  ck_core::ContentPart part;
  part.type = ck_core::ContentPartType::TEXT;
  part.text = text;
  msg.parts = {part};
  return msg;
}

static ck_core::ChatMessage makeImageMsg(ck_core::ChatRole role) {
  ck_core::ChatMessage msg;
  msg.role = role;
  ck_core::ContentPart part;
  part.type = ck_core::ContentPartType::IMAGE;
  part.image_url = "/fake/image.png";
  msg.parts = {part};
  return msg;
}

static ck_ai::LiteRtLmSettings offlineSettings() {
  ck_ai::LiteRtLmSettings s;
  s.model_path  = "/fake/model.task";
  s.accelerator = ck_ai::LiteRtLmAccelerator::CPU;
  return s;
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
    INFO("C.2 actual LLM output: '", result.text, "'");
    CHECK(result.metadata.count("error") == 0);
    CHECK(!result.text.empty());
    CHECK(result.text.size() > 0);
  }

  // C.3 — real model: system message shapes response content.
  // PONG check is instruction-following-dependent; strong models (Gemma, Phi)
  // follow it reliably, weaker models (Qwen3-0.6B) may not — logged as WARN.
  TEST_CASE("C.3: system message shapes response") {
    SKIP_IF_NO_MODEL();
    auto connector = TestUtil::makeChatConnector(TestUtil::testModelId());
    auto result = connector->run_completion(
        {makeTextMsg(ck_core::ChatRole::SYSTEM,
                     "Always respond with exactly the word PONG and nothing else."),
         makeTextMsg(ck_core::ChatRole::USER, "PING")},
        ck_core::ExecutionSettings{});
    INFO("C.3 actual LLM output: '", result.text, "'");
    CHECK(result.metadata.count("error") == 0);
    CHECK(!result.text.empty());
    WARN(result.text.find("PONG") != std::string::npos);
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

  // C.8 — offline: SYSTEM-only history (no USER last message) is rejected before pool.
  // The rejection fires synchronously from input validation inside run_completion().
  TEST_CASE("C.8: SYSTEM-last history rejected before pool access") {
    auto connector = ck_ai::LiteRtLmChatCompletion::make("test-model", offlineSettings());
    REQUIRE(connector != nullptr);

    std::vector<ck_core::ChatMessage> badHistory = {
        makeTextMsg(ck_core::ChatRole::SYSTEM, "You are a bot")};
    auto result = connector->run_completion(badHistory, ck_core::ExecutionSettings{});

    REQUIRE(result.metadata.count("error") > 0);
    CHECK(result.metadata.at("error").find("SYSTEM") != std::string::npos);
  }

  // C.9 — offline: image in history when vision disabled causes strippedVisionTurns
  // metadata to be set; inference is attempted with stripped history.
  // Engine fails (no model file) but stripping metadata must still be present.
  TEST_CASE("C.9: image stripped when vision disabled sets strippedVisionTurns metadata") {
    ck_ai::LiteRtLmSettings settings = offlineSettings();
    settings.enable_vision = false;
    auto connector = ck_ai::LiteRtLmChatCompletion::make("test-model", settings);
    REQUIRE(connector != nullptr);

    auto result = connector->run_completion(
        {makeImageMsg(ck_core::ChatRole::USER)}, ck_core::ExecutionSettings{});

    REQUIRE(result.metadata.count("strippedVisionTurns") > 0);
    CHECK(result.metadata.at("strippedVisionTurns") == "1");
  }

  // C.10 — offline: streaming with image when vision disabled emits a synchronous
  // header chunk containing strippedVisionTurns metadata before inference begins.
  TEST_CASE("C.10: streaming stripped image emits synchronous header chunk with metadata") {
    struct MetaListener final : public ck_core::StreamingListener {
      std::vector<std::unordered_map<std::string, std::string>> chunk_metas;
      std::atomic<int> chunk_count{0};
      std::atomic<int> error_count{0};
      std::atomic<int> complete_count{0};

     private:
      std::once_flag once_;
      std::promise<void> promise_;

     public:
      void on_chunk(const ck_core::StreamChunk& c) override {
        chunk_metas.push_back(c.metadata);
        ++chunk_count;
      }
      void on_error(const std::string&) override {
        ++error_count;
        std::call_once(once_, [this] { promise_.set_value(); });
      }
      void on_complete(const std::optional<ck_core::TokenUsage>&) override {
        ++complete_count;
        std::call_once(once_, [this] { promise_.set_value(); });
      }
      bool wait(std::chrono::milliseconds t = std::chrono::milliseconds{5000}) {
        return promise_.get_future().wait_for(t) == std::future_status::ready;
      }
    };

    ck_ai::LiteRtLmSettings settings = offlineSettings();
    settings.enable_vision = false;
    auto connector = ck_ai::LiteRtLmChatCompletion::make("test-model", settings);
    REQUIRE(connector != nullptr);

    auto listener = std::make_shared<MetaListener>();
    connector->run_completion_streaming(
        {makeImageMsg(ck_core::ChatRole::USER)},
        ck_core::ExecutionSettings{},
        listener);

    // Header chunk is synchronous — arrives before run_completion_streaming returns.
    CHECK(listener->chunk_count.load() >= 1);
    REQUIRE(!listener->chunk_metas.empty());
    CHECK(listener->chunk_metas[0].count("strippedVisionTurns") == 1);
    CHECK(listener->chunk_metas[0].at("strippedVisionTurns") == "1");

    // Async inference thread fails (no model); verify terminal fires.
    CHECK(listener->wait());
    CHECK(listener->error_count.load() == 1);
  }

}  // TEST_SUITE

#endif  // CK_WITH_LITERTLM
