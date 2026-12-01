// Integration tests for end-to-end cancellation via connector.cancel().
//
// All tests require LITERT_MODEL_PATH to point to a valid model and are skipped
// otherwise.  They exercise the full path:
//   connector.cancel()
//     → LiteRtLmChatCompletion::cancel()
//     → LiteRtLmChatSession::cancel_active_stream()
//     → LiteRtLmStreamingContext::cancel()  (emits CANCELLED chunk + on_error)

#include <litekernel/core/ai/AiSettings.h>
#include <litekernel/core/ai/ChatMessage.h>
#include <litekernel/core/ai/ContentPart.h>
#include <litekernel/core/ai/ExecutionSettings.h>
#include <litekernel/core/ai/FinishReason.h>
#include <litekernel/core/ai/InferenceResult.h>
#include <litekernel/core/ai/MetadataKeys.h>
#include <litekernel/core/ai/StreamingCallback.h>
#include <litekernel/core/ai/StreamingChunk.h>
#include <doctest/doctest.h>

#include <atomic>
#include <chrono>
#include <condition_variable>
#include <mutex>
#include <optional>
#include <string>
#include <thread>
#include <vector>

#include "LiteRtLmChatCompletion.h"
#include "LiteRtLmTextGeneration.h"
#include "testutil/ConnectorTestFixture.h"
#include "testutil/FakeStreamingCallback.h"
#include "testutil/ModelGuard.h"

namespace {

namespace ai = ::litekernel::core::ai;
namespace litertlm = ::litekernel::litertlm;

ai::ChatMessage makeUserMsg(const std::string& text) {
  ai::ChatMessage msg;
  msg.role = ai::ChatRole::USER;
  ai::ContentPart part;
  part.type = ai::ContentPartType::TEXT;
  part.text = text;
  msg.parts = {part};
  return msg;
}

// LatchListener that also records finish_reason on the last chunk and supports
// cancelling the connector after N chunks.
struct CancelResult {
  std::string accumulated;
  std::atomic<int> chunk_count{0};
  std::atomic<int> complete_count{0};
  std::atomic<int> error_count{0};
  std::string last_error;
  std::optional<ai::FinishReason> last_finish_reason;
  std::mutex mtx;
  std::condition_variable cv;
  bool done = false;
};

class CancelLatchListener : public ai::StreamingCallback {
 public:
  explicit CancelLatchListener(CancelResult& r,
                               ai::AiConnector* connector = nullptr,
                               int cancel_after_chunks = -1)
      : r_(r), connector_(connector), cancel_after_(cancel_after_chunks) {}

  void on_chunk(const ai::StreamingChunk& chunk) override {
    int n = r_.chunk_count.fetch_add(1) + 1;
    if (!chunk.text.empty()) r_.accumulated += chunk.text;
    if (chunk.finish_reason.has_value()) {
      r_.last_finish_reason = chunk.finish_reason;
    }
    if (connector_ && cancel_after_ > 0 && n >= cancel_after_) {
      connector_->cancel();
    }
  }

  void on_complete(const std::optional<ai::TokenUsage>&) override {
    r_.complete_count.fetch_add(1);
    signal();
  }

  void on_error(const std::string& message) override {
    r_.error_count.fetch_add(1);
    r_.last_error = message;
    signal();
  }

 private:
  void signal() {
    std::lock_guard<std::mutex> lock(r_.mtx);
    r_.done = true;
    r_.cv.notify_one();
  }

  CancelResult& r_;
  ai::AiConnector* connector_;
  int cancel_after_;
};

constexpr auto kTimeout = std::chrono::seconds{60};

bool waitForDone(CancelResult& r) {
  std::unique_lock<std::mutex> lock(r.mtx);
  return r.cv.wait_for(lock, kTimeout, [&r] { return r.done; });
}

}  // namespace

// ─────────────────────────────────────────────────────────────────────────────
// Chat completion cancel tests
// ─────────────────────────────────────────────────────────────────────────────

TEST_SUITE("CancelIntegration — chat completion") {
  TEST_CASE("cancel() on idle connector — no crash, next call succeeds") {
    SKIP_IF_NO_MODEL();

    auto connector = TestUtil::makeChatConnector();
    connector->cancel();  // idle — must be no-op
    connector->cancel();  // double cancel safe

    // Verify connector is still usable.
    auto result = connector->run_completion({makeUserMsg("Say hi.")},
                                            ai::ExecutionSettings{});
    CHECK(result.finish_reason != ai::FinishReason::OTHER);
  }

  TEST_CASE(
      "cancel() mid-stream — CANCELLED chunk emitted, on_error fires, session "
      "reusable") {
    SKIP_IF_NO_MODEL();

    auto connector = TestUtil::makeChatConnector();
    CancelResult r;

    // Cancel after the first real token arrives.
    auto listener = std::make_shared<CancelLatchListener>(
        r, connector.get(), /*cancel_after_chunks=*/1);
    connector->run_completion_streaming(
        {makeUserMsg("Count from 1 to 100 slowly.")}, ai::ExecutionSettings{},
        listener);

    REQUIRE(waitForDone(r));

    // on_error must fire (cancel path).
    CHECK(r.error_count.load() == 1);
    CHECK(r.complete_count.load() == 0);
    // CANCELLED finish_reason chunk must have been emitted.
    REQUIRE(r.last_finish_reason.has_value());
    CHECK(r.last_finish_reason.value() == ai::FinishReason::CANCELLED);

    // Session must be immediately reusable — new request must not get
    // "streaming already in progress".
    CancelResult r2;
    auto listener2 = std::make_shared<CancelLatchListener>(r2);
    connector->run_completion_streaming({makeUserMsg("Say hi.")},
                                        ai::ExecutionSettings{}, listener2);
    REQUIRE(waitForDone(r2));
    CHECK(r2.complete_count.load() == 1);
    CHECK(r2.error_count.load() == 0);
  }

  TEST_CASE("cancel() before first token — session reusable immediately") {
    SKIP_IF_NO_MODEL();

    auto connector = TestUtil::makeChatConnector();
    CancelResult r;

    // Cancel immediately after streaming starts, before any chunk fires.
    auto listener = std::make_shared<CancelLatchListener>(r);
    connector->run_completion_streaming(
        {makeUserMsg("Write a 10000 word essay.")}, ai::ExecutionSettings{},
        listener);
    // Cancel from this thread concurrently with the streaming thread.
    connector->cancel();

    REQUIRE(waitForDone(r));
    // Either cancellation or on_complete — whichever won the race.
    CHECK(r.error_count.load() + r.complete_count.load() == 1);

    // Session must be reusable regardless of who won.
    auto result = connector->run_completion({makeUserMsg("Say hi.")},
                                            ai::ExecutionSettings{});
    CHECK(result.finish_reason != ai::FinishReason::OTHER);
  }

  TEST_CASE("blocking run_completion after streaming cancel succeeds") {
    SKIP_IF_NO_MODEL();

    auto connector = TestUtil::makeChatConnector();
    CancelResult r;

    // Start streaming and cancel after 2 chunks.
    auto listener =
        std::make_shared<CancelLatchListener>(r, connector.get(), 2);
    connector->run_completion_streaming({makeUserMsg("Count to 100.")},
                                        ai::ExecutionSettings{}, listener);
    REQUIRE(waitForDone(r));
    CHECK(r.error_count.load() == 1);

    // Blocking call must succeed after cancel.
    auto result = connector->run_completion({makeUserMsg("One word: hello.")},
                                            ai::ExecutionSettings{});
    CHECK(!result.text.empty());
  }
}

// ─────────────────────────────────────────────────────────────────────────────
// Text generation cancel tests
// ─────────────────────────────────────────────────────────────────────────────

TEST_SUITE("CancelIntegration — text generation") {
  TEST_CASE("LiteRtLmTextGeneration cancel() on idle — no crash") {
    SKIP_IF_NO_MODEL();
    auto connector = TestUtil::makeTextConnector();
    connector->cancel();
    connector->cancel();
    CHECK(true);
  }

  TEST_CASE(
      "LiteRtLmTextGeneration cancel() mid-stream — on_error fires, CANCELLED "
      "chunk emitted") {
    SKIP_IF_NO_MODEL();

    auto connector = TestUtil::makeTextConnector();
    CancelResult r;

    auto listener =
        std::make_shared<CancelLatchListener>(r, connector.get(), 1);
    connector->run_generation_streaming("Count from 1 to 1000.",
                                        ai::ExecutionSettings{}, listener);

    REQUIRE(waitForDone(r));
    CHECK(r.error_count.load() == 1);
    REQUIRE(r.last_finish_reason.has_value());
    CHECK(r.last_finish_reason.value() == ai::FinishReason::CANCELLED);

    // Text generation creates a new Conversation per call — next call must
    // work.
    CancelResult r2;
    auto listener2 = std::make_shared<CancelLatchListener>(r2);
    connector->run_generation_streaming("Say hi.", ai::ExecutionSettings{},
                                        listener2);
    REQUIRE(waitForDone(r2));
    CHECK(r2.complete_count.load() == 1);
    CHECK(r2.error_count.load() == 0);
  }
}

// ─────────────────────────────────────────────────────────────────────────────
// Blocking-call cancel tests
// ─────────────────────────────────────────────────────────────────────────────

TEST_SUITE("CancelIntegration — blocking") {
  TEST_CASE("cancel() from another thread ends a blocking generation") {
    SKIP_IF_NO_MODEL();
    auto connector = TestUtil::makeTextConnector();
    std::atomic<bool> returned{false};
    std::thread canceller([&] {
      std::this_thread::sleep_for(std::chrono::milliseconds(500));
      while (!returned) {
        connector->cancel();
        std::this_thread::sleep_for(std::chrono::milliseconds(100));
      }
    });

    const auto result = connector->run_generation(
        "Count from 1 to 1000, one number per line.", ai::ExecutionSettings{});
    returned = true;
    canceller.join();

    CHECK(result.finish_reason == ai::FinishReason::CANCELLED);

    const auto next =
        connector->run_generation("Say hi.", ai::ExecutionSettings{});
    CHECK(next.finish_reason != ai::FinishReason::CANCELLED);
    CHECK_FALSE(next.text.empty());
  }
}
