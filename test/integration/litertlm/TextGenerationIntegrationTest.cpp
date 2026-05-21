// Integration tests for LiteRtLmTextGeneration.
// Tests 6.5–6.6: require real model at LITERT_MODEL_PATH.
// Skipped on CI where no model is present.

#include <cortexkernel/core/ai/AiSettings.h>
#include <cortexkernel/core/ai/ExecutionSettings.h>
#include <cortexkernel/core/ai/FinishReason.h>
#include <cortexkernel/core/ai/StreamingCallback.h>
#include <cortexkernel/core/ai/StreamingChunk.h>
#include <cortexkernel/core/ai/TokenUsage.h>
#include <doctest/doctest.h>

#include <atomic>
#include <chrono>
#include <condition_variable>
#include <memory>
#include <mutex>
#include <optional>
#include <string>

#include "LiteRtLmTextGeneration.h"
#include "testutil/ConnectorTestFixture.h"
#include "testutil/ModelGuard.h"

namespace {

namespace ai = ::cortexkernel::core::ai;
namespace litertlm = ::cortexkernel::litertlm;

// ── Streaming helpers (mirrors StreamingIntegrationTest.cpp pattern) ───────

struct StreamResult {
  std::string accumulated;
  std::atomic<int> chunk_count{0};
  std::atomic<int> complete_count{0};
  std::atomic<int> error_count{0};
  std::string last_error;
  std::mutex mtx;
  std::condition_variable cv;
  bool done = false;
};

class LatchListener final : public ai::StreamingCallback {
 public:
  explicit LatchListener(StreamResult& r) : r_(r) {}

  void on_chunk(const ai::StreamingChunk& chunk) override {
    r_.accumulated += chunk.text;
    r_.chunk_count.fetch_add(1);
  }
  void on_complete(const std::optional<ai::TokenUsage>&) override {
    r_.complete_count.fetch_add(1);
    std::lock_guard<std::mutex> lock(r_.mtx);
    r_.done = true;
    r_.cv.notify_one();
  }
  void on_error(const std::string& message) override {
    r_.error_count.fetch_add(1);
    r_.last_error = message;
    std::lock_guard<std::mutex> lock(r_.mtx);
    r_.done = true;
    r_.cv.notify_one();
  }

 private:
  StreamResult& r_;
};

// ── Factory helper ─────────────────────────────────────────────────────────

static std::shared_ptr<litertlm::LiteRtLmTextGeneration> makeTextGen() {
  litertlm::LiteRtLmTextGeneration::Config cfg;
  cfg.modelId = TestUtil::testModelId();
  cfg.engineConfig.modelPath = getLiteRtModelPath();
  cfg.engineConfig.accelerator = ai::AiAccelerator::CPU;
  return std::make_shared<litertlm::LiteRtLmTextGeneration>(cfg);
}

}  // namespace

TEST_SUITE("LiteRtLmTextGeneration [integration]") {
  // ─────────────────────────────────────────────────────────────────────────
  // Test 6.5 — real model produces non-empty output for valid prompt
  // ─────────────────────────────────────────────────────────────────────────

  TEST_CASE("6.5 real model produces non-empty output for valid prompt") {
    SKIP_IF_NO_MODEL();
    auto tg = makeTextGen();
    auto result = tg->run_generation("Hello", ai::ExecutionSettings{});
    INFO("actual LLM output: '", result.text, "'");
    CHECK(result.finish_reason == ai::FinishReason::STOP);
    CHECK(!result.text.empty());
  }

  // ─────────────────────────────────────────────────────────────────────────
  // Test 6.6 — streaming output matches blocking output with greedy settings
  // ─────────────────────────────────────────────────────────────────────────

  TEST_CASE(
      "6.6 streaming output matches blocking output with greedy settings") {
    SKIP_IF_NO_MODEL();

    // temperature=0 forces greedy/deterministic output so both calls agree.
    ai::ExecutionSettings exec;
    exec.max_tokens = 64;
    exec.temperature = 0.0f;

    const std::string prompt = "The sky is";

    // Blocking result — first instance.
    auto tg1 = makeTextGen();
    const auto blocking = tg1->run_generation(prompt, exec);
    REQUIRE(!blocking.text.empty());
    CHECK(blocking.finish_reason == ai::FinishReason::STOP);

    // Streaming result — second instance (fresh engine, same determinism).
    auto tg2 = makeTextGen();
    StreamResult r;
    tg2->run_generation_streaming(prompt, exec,
                                  std::make_shared<LatchListener>(r));

    std::unique_lock<std::mutex> lock(r.mtx);
    bool signalled =
        r.cv.wait_for(lock, std::chrono::seconds(120), [&r] { return r.done; });
    REQUIRE(signalled);

    REQUIRE(r.complete_count.load() == 1);
    CHECK(r.error_count.load() == 0);
    CHECK(!r.accumulated.empty());
    CHECK(r.accumulated == blocking.text);
  }

}  // TEST_SUITE
