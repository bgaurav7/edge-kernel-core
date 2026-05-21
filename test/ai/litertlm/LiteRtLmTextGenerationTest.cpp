// Unit and component tests for LiteRtLmTextGeneration.
// Tests 6.1–6.4: no model required.
//
// BLOCKER note (tests 6.2–6.4):
// LiteRtLmTextGeneration has no injection constructor for LiteRtLmEngine or
// LiteRtLmEnginePool. Production code modification is forbidden per Epic 6
// mandate. Tests 6.2–6.4 therefore use a non-existent model path so that
// acquireLease() fails gracefully (returns error, no crash, no hang) and
// verify correct error-path behavior rather than pool-acquisition counts.
// The streaming empty-prompt check (run_generation_streaming) IS testable
// offline because it fires synchronously before pool access.

#include <cortexkernel/core/ai/AiSettings.h>
#include <cortexkernel/core/ai/ChatCompletionConnector.h>
#include <cortexkernel/core/ai/EmbeddingGenerationConnector.h>
#include <cortexkernel/core/ai/ExecutionSettings.h>
#include <cortexkernel/core/ai/FinishReason.h>
#include <cortexkernel/core/ai/MetadataKeys.h>
#include <cortexkernel/core/ai/MetadataValues.h>
#include <cortexkernel/core/ai/StreamingCallback.h>
#include <cortexkernel/core/ai/StreamingChunk.h>
#include <cortexkernel/core/ai/TextGenerationConnector.h>
#include <cortexkernel/core/ai/TokenUsage.h>
#include <cortexkernel/core/ai/litertlm/LiteRtLm.h>
#include <doctest/doctest.h>

#include <atomic>
#include <chrono>
#include <condition_variable>
#include <memory>
#include <mutex>
#include <optional>
#include <string>

#include "LiteRtLmTextGeneration.h"
#include "testutil/FakeStreamingCallback.h"

namespace {

namespace ai = ::cortexkernel::core::ai;
namespace litertlm = ::cortexkernel::litertlm;

// ── Streaming helpers ──────────────────────────────────────────────────────

struct StreamResult {
  std::string accumulated;
  std::atomic<int> chunk_count{0};
  std::atomic<int> complete_count{0};
  std::atomic<int> error_count{0};
  std::string last_error;
  std::mutex mtx;
  std::condition_variable cv;
  bool done = false;

  void wait() {
    std::unique_lock<std::mutex> lock(mtx);
    cv.wait_for(lock, std::chrono::seconds(2), [this] { return done; });
  }
};

class SimpleCallback : public ai::StreamingCallback {
 public:
  explicit SimpleCallback(StreamResult* res) : res_(res) {}

  void on_chunk(const ai::StreamingChunk& chunk) override {
    res_->accumulated += chunk.text;
    res_->chunk_count++;
  }

  void on_complete(const std::optional<ai::TokenUsage>& usage) override {
    (void)usage;
    std::lock_guard<std::mutex> lock(res_->mtx);
    res_->complete_count++;
    res_->done = true;
    res_->cv.notify_one();
  }

  void on_error(const std::string& message) override {
    std::lock_guard<std::mutex> lock(res_->mtx);
    res_->last_error = message;
    res_->error_count++;
    res_->done = true;
    res_->cv.notify_one();
  }

 private:
  StreamResult* res_;
};

}  // namespace

// ─────────────────────────────────────────────────────────────────────────────

TEST_SUITE("LiteRTLM TextGeneration — offline unit tests") {
  // 6.1: Factory creates correct implementation without model I/O.
  TEST_CASE(
      "6.1: LiteRTLM TextGeneration factory construction is offline-safe") {
    ai::AiSettings settings;
    settings.model_path = "/non/existent/path.task";
    settings.accelerator = ai::AiAccelerator::CPU;

    auto tg = ai::litertlm::LiteRtLm::make_text_generation("test-tg", settings);
    REQUIRE(tg != nullptr);
    CHECK(tg->fetch_model_id() == "test-tg");
  }

  // 6.2: fetchAttributes returns correct static set.
  TEST_CASE("6.2: fetchAttributes returns static LiteRTLM TG capabilities") {
    ai::AiSettings settings;
    settings.model_path = "/non/existent/path.task";
    auto tg = ai::litertlm::LiteRtLm::make_text_generation("test", settings);

    auto attrs = tg->fetch_attributes();
    CHECK(attrs.at(ai::MetadataKeys::STREAMING_CAPABILITY) ==
          ai::MetadataValues::STREAMING_CAPABILITY_TOKEN);
    CHECK(attrs.at(ai::MetadataKeys::SUPPORTS_VISION) ==
          ai::MetadataValues::VALUE_FALSE);
    CHECK(attrs.at(ai::MetadataKeys::SUPPORTS_AUDIO) ==
          ai::MetadataValues::VALUE_FALSE);
  }

  // 6.3: run_generation handles failed engine acquisition gracefully.
  TEST_CASE("6.3: run_generation returns error result on failed lease") {
    ai::AiSettings settings;
    settings.model_path = "/non/existent/path.task";
    auto tg = ai::litertlm::LiteRtLm::make_text_generation("test", settings);

    ai::ExecutionSettings exec;
    auto result = tg->run_generation("hello", exec);

    CHECK(result.text.empty());
    CHECK(result.finish_reason == ai::FinishReason::OTHER);
    CHECK(result.metadata.count(ai::MetadataKeys::ERROR) > 0);
  }

  // 6.4: run_generation_streaming empty prompt validation.
  // Note: Empty prompt is a synchronous check before Detach thread/pool.
  TEST_CASE("6.4: run_generation_streaming rejects empty prompt") {
    ai::AiSettings settings;
    settings.model_path = "/fake/model.task";
    auto tg = ai::litertlm::LiteRtLm::make_text_generation("test", settings);

    StreamResult res;
    auto callback = std::make_shared<SimpleCallback>(&res);
    ai::ExecutionSettings exec;

    tg->run_generation_streaming("", exec, callback);
    res.wait();

    CHECK(res.error_count == 1);
    CHECK_FALSE(res.last_error.empty());
  }
}

// ─────────────────────────────────────────────────────────────────────────────
// Online tests — Require LITERT_MODEL_PATH
// ─────────────────────────────────────────────────────────────────────────────

TEST_SUITE("LiteRTLM TextGeneration — online unit tests" * doctest::skip()) {
  TEST_CASE("6.5: Blocking generation returns text and STOP reason") {
    const char* modelPath = std::getenv("LITERT_MODEL_PATH");
    if (!modelPath) return;

    ai::AiSettings settings;
    settings.model_path = modelPath;
    auto tg = ai::litertlm::LiteRtLm::make_text_generation("gemma", settings);

    ai::ExecutionSettings exec;
    exec.max_tokens = 5;
    auto result =
        tg->run_generation("Say the word 'Banana' and nothing else.", exec);

    CHECK_FALSE(result.text.empty());
    // May be LENGTH or STOP depending on exact output.
    CHECK(result.finish_reason != ai::FinishReason::OTHER);
  }

  TEST_CASE("6.6: Streaming generation delivers chunks") {
    const char* modelPath = std::getenv("LITERT_MODEL_PATH");
    if (!modelPath) return;

    ai::AiSettings settings;
    settings.model_path = modelPath;
    auto tg = ai::litertlm::LiteRtLm::make_text_generation("gemma", settings);

    StreamResult res;
    auto callback = std::make_shared<SimpleCallback>(&res);
    ai::ExecutionSettings exec;
    exec.max_tokens = 10;

    tg->run_generation_streaming("Tell me a short 3-word joke.", exec,
                                 callback);
    res.wait();

    CHECK(res.error_count == 0);
    CHECK(res.complete_count == 1);
    CHECK(res.chunk_count > 0);
    CHECK_FALSE(res.accumulated.empty());
  }
}
