// Integration tests for LiteRtLmTextGeneration.
// Tests 6.5–6.6: require real model at LITERT_MODEL_PATH.
// Skipped on CI where no model is present.

#include <doctest/doctest.h>
#include "testutil/ModelGuard.h"
#include "testutil/ConnectorTestFixture.h"

#include "LiteRtLmTextGeneration.h"

#include <com/cortexswarm/cortexkernel/ai/litertlm/LiteRtLmSettings.h>
#include <com/cortexswarm/cortexkernel/core/ExecutionSettings.h>
#include <com/cortexswarm/cortexkernel/core/FinishReason.h>
#include <com/cortexswarm/cortexkernel/core/StreamChunk.h>
#include <com/cortexswarm/cortexkernel/core/StreamingListener.h>
#include <com/cortexswarm/cortexkernel/core/TokenUsage.h>

#include <atomic>
#include <chrono>
#include <condition_variable>
#include <memory>
#include <mutex>
#include <optional>
#include <string>

namespace {

namespace ck_ai = com::cortexswarm::cortexkernel::ai::litertlm;
namespace ck_core = com::cortexswarm::cortexkernel::core;
namespace ck_lm = cortexkernel::litertlm;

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

class LatchListener final : public ck_core::StreamingListener {
 public:
  explicit LatchListener(StreamResult& r) : r_(r) {}

  void on_chunk(const ck_core::StreamChunk& chunk) override {
    r_.accumulated += chunk.text;
    r_.chunk_count.fetch_add(1);
  }
  void on_complete(const std::optional<ck_core::TokenUsage>&) override {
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

static std::shared_ptr<ck_lm::LiteRtLmTextGeneration> makeTextGen() {
  ck_lm::LiteRtLmTextGeneration::Config cfg;
  cfg.modelId = TestUtil::testModelId();
  cfg.engineConfig.modelPath = getLiteRtModelPath();
  cfg.engineConfig.accelerator = ck_ai::LiteRtLmAccelerator::CPU;
  return std::make_shared<ck_lm::LiteRtLmTextGeneration>(cfg);
}

}  // namespace

TEST_SUITE("LiteRtLmTextGeneration [integration]") {

  // ─────────────────────────────────────────────────────────────────────────
  // Test 6.5 — real model produces non-empty output for valid prompt
  // ─────────────────────────────────────────────────────────────────────────

  TEST_CASE("6.5 real model produces non-empty output for valid prompt") {
    SKIP_IF_NO_MODEL();
    auto tg = makeTextGen();
    auto result = tg->run_generation("Hello", ck_core::ExecutionSettings{});
    INFO("actual LLM output: '", result.text, "'");
    CHECK(result.finish_reason == ck_core::FinishReason::STOP);
    CHECK(!result.text.empty());
  }

  // ─────────────────────────────────────────────────────────────────────────
  // Test 6.6 — streaming output matches blocking output with greedy settings
  // ─────────────────────────────────────────────────────────────────────────

  TEST_CASE("6.6 streaming output matches blocking output with greedy settings") {
    SKIP_IF_NO_MODEL();

    // temperature=0 forces greedy/deterministic output so both calls agree.
    ck_core::ExecutionSettings exec;
    exec.max_tokens = 64;
    exec.temperature = 0.0f;

    const std::string prompt = "The sky is";

    // Blocking result — first instance.
    auto tg1 = makeTextGen();
    const auto blocking = tg1->run_generation(prompt, exec);
    REQUIRE(!blocking.text.empty());
    CHECK(blocking.finish_reason == ck_core::FinishReason::STOP);

    // Streaming result — second instance (fresh engine, same determinism).
    auto tg2 = makeTextGen();
    StreamResult r;
    tg2->run_generation_streaming(prompt, exec, std::make_shared<LatchListener>(r));

    std::unique_lock<std::mutex> lock(r.mtx);
    bool signalled = r.cv.wait_for(lock, std::chrono::seconds(120), [&r] { return r.done; });
    REQUIRE(signalled);

    REQUIRE(r.complete_count.load() == 1);
    CHECK(r.error_count.load() == 0);
    CHECK(!r.accumulated.empty());
    CHECK(r.accumulated == blocking.text);
  }

}  // TEST_SUITE
