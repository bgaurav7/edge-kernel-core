#include <doctest/doctest.h>

#ifdef CK_WITH_LITERTLM

#include "LiteRtLmChatCompletion.h"

#include <com/cortexswarm/cortexkernel/ai/litertlm/LiteRtLmSettings.h>
#include <com/cortexswarm/cortexkernel/core/ChatMessage.h>
#include <com/cortexswarm/cortexkernel/core/ChatRole.h>
#include <com/cortexswarm/cortexkernel/core/ContentPart.h>
#include <com/cortexswarm/cortexkernel/core/ContentPartType.h>
#include <com/cortexswarm/cortexkernel/core/ExecutionSettings.h>
#include <com/cortexswarm/cortexkernel/core/StreamChunk.h>
#include <com/cortexswarm/cortexkernel/core/StreamingListener.h>
#include <com/cortexswarm/cortexkernel/core/TokenUsage.h>

#include <atomic>
#include <chrono>
#include <condition_variable>
#include <cstdlib>
#include <mutex>
#include <optional>
#include <string>
#include <vector>

namespace lime_ai = com::cortexswarm::cortexkernel::ai::litertlm;
namespace lime_core = com::cortexswarm::cortexkernel::core;

namespace {

lime_core::ChatMessage makeUserMsg(const std::string& text) {
  lime_core::ChatMessage msg;
  msg.role = lime_core::ChatRole::USER;
  lime_core::ContentPart part;
  part.type = lime_core::ContentPartType::TEXT;
  part.text = text;
  msg.parts = {part};
  return msg;
}

// Blocking helper: runs streaming and waits up to timeout_sec for completion.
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

class LatchListener : public lime_core::StreamingListener {
 public:
  explicit LatchListener(StreamResult& r) : r_(r) {}

  void on_chunk(const lime_core::StreamChunk& chunk) override {
    r_.accumulated += chunk.text;
    r_.chunk_count.fetch_add(1);
  }
  void on_complete(const std::optional<lime_core::TokenUsage>&) override {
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

}  // namespace

TEST_CASE("Streaming — on_chunk fires at least once") {
  const char* modelPath = std::getenv("LITERT_MODEL_PATH");
  if (!modelPath) {
    MESSAGE("LITERT_MODEL_PATH unset — skipping streaming tests");
    return;
  }

  lime_ai::LiteRtLmSettings settings;
  settings.model_path = modelPath;
  settings.accelerator = lime_ai::LiteRtLmAccelerator::CPU;
  auto cc = lime_ai::LiteRtLmChatCompletion::make("gemma-4-E2B-it", settings);

  StreamResult r;
  cc->run_completion_streaming(
      {makeUserMsg("What is 2 + 2?")},
      lime_core::ExecutionSettings{},
      std::make_shared<LatchListener>(r));

  std::unique_lock<std::mutex> lock(r.mtx);
  r.cv.wait_for(lock, std::chrono::seconds(120), [&r] { return r.done; });

  CHECK(r.chunk_count.load() >= 1);
  CHECK(r.complete_count.load() == 1);
  CHECK(r.error_count.load() == 0);
  CHECK(!r.accumulated.empty());
}

TEST_CASE("Streaming — on_complete fires exactly once, on_error zero times") {
  const char* modelPath = std::getenv("LITERT_MODEL_PATH");
  if (!modelPath) {
    MESSAGE("LITERT_MODEL_PATH unset — skipping streaming tests");
    return;
  }

  lime_ai::LiteRtLmSettings settings;
  settings.model_path = modelPath;
  settings.accelerator = lime_ai::LiteRtLmAccelerator::CPU;
  auto cc = lime_ai::LiteRtLmChatCompletion::make("gemma-4-E2B-it", settings);

  StreamResult r;
  cc->run_completion_streaming(
      {makeUserMsg("Say 'hello'.")},
      lime_core::ExecutionSettings{},
      std::make_shared<LatchListener>(r));

  std::unique_lock<std::mutex> lock(r.mtx);
  r.cv.wait_for(lock, std::chrono::seconds(120), [&r] { return r.done; });

  CHECK(r.complete_count.load() == 1);
  CHECK(r.error_count.load() == 0);
}

TEST_CASE("Streaming — accumulated text matches blocking result") {
  const char* modelPath = std::getenv("LITERT_MODEL_PATH");
  if (!modelPath) {
    MESSAGE("LITERT_MODEL_PATH unset — skipping streaming tests");
    return;
  }

  lime_ai::LiteRtLmSettings settings;
  settings.model_path = modelPath;
  settings.accelerator = lime_ai::LiteRtLmAccelerator::CPU;
  auto cc = lime_ai::LiteRtLmChatCompletion::make("gemma-4-E2B-it", settings);

  lime_core::ExecutionSettings exec;
  exec.max_tokens = 64;
  exec.temperature = 0.0f;

  const auto history = std::vector<lime_core::ChatMessage>{
      makeUserMsg("What is 2 + 2? Answer in one word.")};

  // Blocking result
  const auto blocking = cc->run_completion(history, exec);
  REQUIRE(!blocking.text.empty());

  // Streaming result
  StreamResult r;
  cc->run_completion_streaming(history, exec, std::make_shared<LatchListener>(r));

  std::unique_lock<std::mutex> lock(r.mtx);
  r.cv.wait_for(lock, std::chrono::seconds(120), [&r] { return r.done; });

  REQUIRE(r.complete_count.load() == 1);
  CHECK(r.error_count.load() == 0);
  CHECK(!r.accumulated.empty());
  CHECK(r.accumulated == blocking.text);
}

TEST_CASE("Streaming — empty history fires on_error") {
  const char* modelPath = std::getenv("LITERT_MODEL_PATH");
  if (!modelPath) {
    MESSAGE("LITERT_MODEL_PATH unset — skipping streaming tests");
    return;
  }

  lime_ai::LiteRtLmSettings settings;
  settings.model_path = modelPath;
  auto cc = lime_ai::LiteRtLmChatCompletion::make("test", settings);

  StreamResult r;
  cc->run_completion_streaming(
      {},
      lime_core::ExecutionSettings{},
      std::make_shared<LatchListener>(r));

  // on_error fires synchronously for validation failures (no thread spawned)
  CHECK(r.error_count.load() == 1);
  CHECK(r.complete_count.load() == 0);
}

#endif  // CK_WITH_LITERTLM
