#include <cortexkernel/core/ai/ChatCompletionConnector.h>
#include <cortexkernel/core/ai/MetadataKeys.h>
#include <cortexkernel/core/ai/StreamingCallback.h>
#include <cortexkernel/core/ai/StreamingChunk.h>
#include <cortexkernel/core/ai/ToolResult.h>
#include <doctest/doctest.h>

#include <atomic>
#include <chrono>
#include <condition_variable>
#include <memory>
#include <mutex>
#include <string>
#include <vector>

namespace {

namespace ai = ::cortexkernel::core::ai;

struct StreamState {
  std::string text;
  std::atomic<bool> done{false};
  std::mutex mtx;
  std::condition_variable cv;
};

class SimpleCallback : public ai::StreamingCallback {
 public:
  explicit SimpleCallback(StreamState* s) : state(s) {}
  void on_chunk(const ai::StreamingChunk& chunk) override {
    state->text += chunk.text;
  }
  void on_complete(const std::optional<ai::TokenUsage>& usage) override {
    (void)usage;
    state->done = true;
    state->cv.notify_one();
  }
  void on_error(const std::string& message) override {
    (void)message;
    state->done = true;
    state->cv.notify_one();
  }

 private:
  StreamState* state;
};

class FakeCC : public ai::ChatCompletionConnector {
 public:
  std::string fetch_model_id() override { return "fake"; }
  std::unordered_map<std::string, std::string> fetch_attributes() override {
    return {{"a", "b"}};
  }
  ai::ModelInfo fetch_model_info() override {
    return {"fake", "Fake", {{"a", "b"}}};
  }
  void cancel() override {}

  ai::InferenceResult run_completion(
      const std::vector<ai::ChatMessage>& history,
      const ai::ExecutionSettings& settings) override {
    (void)history;
    (void)settings;
    ai::InferenceResult r;
    r.text = "Chat response";
    r.finish_reason = ai::FinishReason::STOP;
    r.metadata[ai::MetadataKeys::USAGE_TOTAL] = "42";
    return r;
  }

  ai::InferenceResult submit_tool_result(
      const ai::ToolResult& result,
      const ai::ExecutionSettings& settings) override {
    (void)result;
    (void)settings;
    ai::InferenceResult r;
    r.text = "Chat response";
    r.finish_reason = ai::FinishReason::STOP;
    return r;
  }

  void run_completion_streaming(
      const std::vector<ai::ChatMessage>& history,
      const ai::ExecutionSettings& settings,
      const std::shared_ptr<ai::StreamingCallback>& listener) override {
    (void)history;
    (void)settings;
    ai::StreamingChunk chunk;
    chunk.text = "Chat response";
    chunk.index = 0;
    listener->on_chunk(chunk);
    listener->on_complete(std::nullopt);
  }
};

}  // namespace

TEST_SUITE("ChatCompletionConnector Contract") {
  TEST_CASE("Blocking completion returns result and usage") {
    auto cc = std::make_shared<FakeCC>();
    ai::ExecutionSettings exec;
    auto result = cc->run_completion({}, exec);

    CHECK(result.text == "Chat response");
    CHECK(result.finish_reason == ai::FinishReason::STOP);
    CHECK(result.metadata.at(ai::MetadataKeys::USAGE_TOTAL) == "42");
  }

  TEST_CASE("Streaming completion delivers content via callback") {
    auto cc = std::make_shared<FakeCC>();
    StreamState state;
    auto callback = std::make_shared<SimpleCallback>(&state);
    ai::ExecutionSettings exec;

    cc->run_completion_streaming({}, exec, callback);

    std::unique_lock<std::mutex> lock(state.mtx);
    state.cv.wait_for(lock, std::chrono::seconds(1),
                      [&] { return state.done.load(); });

    CHECK(state.done);
    CHECK(state.text == "Chat response");
  }
}
