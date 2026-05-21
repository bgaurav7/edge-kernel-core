#include <cortexkernel/core/ai/AiSettings.h>
#include <cortexkernel/core/ai/ChatCompletionConnector.h>
#include <cortexkernel/core/ai/ChatMessage.h>
#include <cortexkernel/core/ai/ContentPart.h>
#include <cortexkernel/core/ai/EmbeddingGenerationConnector.h>
#include <cortexkernel/core/ai/ExecutionSettings.h>
#include <cortexkernel/core/ai/MetadataKeys.h>
#include <cortexkernel/core/ai/StreamingCallback.h>
#include <cortexkernel/core/ai/StreamingChunk.h>
#include <cortexkernel/core/ai/TextGenerationConnector.h>
#include <cortexkernel/core/ai/TokenUsage.h>
#include <cortexkernel/core/ai/litertlm/LiteRtLm.h>
#include <doctest/doctest.h>

#include <atomic>
#include <chrono>
#include <condition_variable>
#include <cstdlib>
#include <mutex>
#include <optional>
#include <string>
#include <vector>

#include "LiteRtLmChatCompletion.h"
#include "testutil/ConnectorTestFixture.h"
#include "testutil/FakeStreamingCallback.h"
#include "testutil/ModelGuard.h"

namespace {

namespace ai = ::cortexkernel::core::ai;
namespace litertlm = ::cortexkernel::litertlm;

ai::ChatMessage makeUserMsg(const std::string& text) {
  ai::ChatMessage msg;
  msg.role = ai::ChatRole::USER;
  ai::ContentPart part;
  part.type = ai::ContentPartType::TEXT;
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

class LatchListener : public ai::StreamingCallback {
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

}  // namespace

TEST_CASE("Streaming — on_chunk fires at least once") {
  SKIP_IF_NO_MODEL();
  const char* modelPath = getLiteRtModelPath();

  ai::AiSettings settings;
  settings.model_path = modelPath;
  settings.accelerator = ai::AiAccelerator::CPU;
  auto cc = ai::litertlm::LiteRtLm::make_chat_completion(
      TestUtil::testModelId(), settings);

  StreamResult r;
  cc->run_completion_streaming({makeUserMsg("What is 2 + 2?")},
                               ai::ExecutionSettings{},
                               std::make_shared<LatchListener>(r));

  std::unique_lock<std::mutex> lock(r.mtx);
  r.cv.wait_for(lock, std::chrono::seconds(120), [&r] { return r.done; });

  CHECK(r.chunk_count.load() >= 1);
  CHECK(r.complete_count.load() == 1);
  CHECK(r.error_count.load() == 0);
  CHECK(!r.accumulated.empty());
}

TEST_CASE("Streaming — on_complete fires exactly once, on_error zero times") {
  SKIP_IF_NO_MODEL();
  const char* modelPath = getLiteRtModelPath();

  ai::AiSettings settings;
  settings.model_path = modelPath;
  settings.accelerator = ai::AiAccelerator::CPU;
  auto cc = ai::litertlm::LiteRtLm::make_chat_completion(
      TestUtil::testModelId(), settings);

  StreamResult r;
  cc->run_completion_streaming({makeUserMsg("Say 'hello'.")},
                               ai::ExecutionSettings{},
                               std::make_shared<LatchListener>(r));

  std::unique_lock<std::mutex> lock(r.mtx);
  r.cv.wait_for(lock, std::chrono::seconds(120), [&r] { return r.done; });

  CHECK(r.complete_count.load() == 1);
  CHECK(r.error_count.load() == 0);
}

TEST_CASE("Streaming — accumulated text matches blocking result") {
  SKIP_IF_NO_MODEL();
  const char* modelPath = getLiteRtModelPath();

  ai::AiSettings settings;
  settings.model_path = modelPath;
  settings.accelerator = ai::AiAccelerator::CPU;
  auto cc = ai::litertlm::LiteRtLm::make_chat_completion(
      TestUtil::testModelId(), settings);

  ai::ExecutionSettings exec;
  exec.max_tokens = 64;
  exec.temperature = 0.0f;

  const auto history = std::vector<ai::ChatMessage>{
      makeUserMsg("What is 2 + 2? Answer in one word.")};

  // Blocking result
  const auto blocking = cc->run_completion(history, exec);
  REQUIRE(!blocking.text.empty());

  // Streaming result
  StreamResult r;
  cc->run_completion_streaming(history, exec,
                               std::make_shared<LatchListener>(r));

  std::unique_lock<std::mutex> lock(r.mtx);
  r.cv.wait_for(lock, std::chrono::seconds(120), [&r] { return r.done; });

  REQUIRE(r.complete_count.load() == 1);
  CHECK(r.error_count.load() == 0);
  CHECK(!r.accumulated.empty());
  CHECK(r.accumulated == blocking.text);
}

TEST_CASE("Streaming — empty history fires on_error") {
  SKIP_IF_NO_MODEL();
  const char* modelPath = getLiteRtModelPath();

  ai::AiSettings settings;
  settings.model_path = modelPath;
  auto cc = ai::litertlm::LiteRtLm::make_chat_completion("test", settings);

  StreamResult r;
  cc->run_completion_streaming({}, ai::ExecutionSettings{},
                               std::make_shared<LatchListener>(r));

  // on_error fires synchronously for validation failures (no thread spawned)
  CHECK(r.error_count.load() == 1);
  CHECK(r.complete_count.load() == 0);
}
