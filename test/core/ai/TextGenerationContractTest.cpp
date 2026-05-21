#include <cortexkernel/core/ai/MetadataKeys.h>
#include <cortexkernel/core/ai/StreamingCallback.h>
#include <cortexkernel/core/ai/StreamingChunk.h>
#include <cortexkernel/core/ai/TextGenerationConnector.h>
#include <doctest/doctest.h>

#include <atomic>
#include <chrono>
#include <condition_variable>
#include <memory>
#include <mutex>
#include <string>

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

class FakeTG : public ai::TextGenerationConnector {
 public:
  std::string fetch_model_id() override { return "fake"; }
  std::unordered_map<std::string, std::string> fetch_attributes() override {
    return {{"foo", "bar"}};
  }
  ai::ModelInfo fetch_model_info() override {
    return {"fake", "Fake", {{"foo", "bar"}}};
  }
  void cancel() override {}

  ai::InferenceResult run_generation(
      const std::string& prompt,
      const ai::ExecutionSettings& settings) override {
    (void)settings;
    ai::InferenceResult r;
    r.text = "Response to: " + prompt;
    r.finish_reason = ai::FinishReason::STOP;
    r.metadata[ai::MetadataKeys::ESTIMATED_TOKENS] = "10";
    return r;
  }

  void run_generation_streaming(
      const std::string& prompt, const ai::ExecutionSettings& settings,
      const std::shared_ptr<ai::StreamingCallback>& listener) override {
    (void)settings;
    ai::StreamingChunk chunk;
    chunk.text = "Response to: " + prompt;
    chunk.index = 0;
    listener->on_chunk(chunk);
    listener->on_complete(std::nullopt);
  }
};

}  // namespace

TEST_SUITE("TextGenerationConnector Contract") {
  TEST_CASE("Blocking generation returns text and metadata") {
    auto tg = std::make_shared<FakeTG>();
    ai::ExecutionSettings exec;
    auto result = tg->run_generation("hello", exec);

    CHECK(result.text == "Response to: hello");
    CHECK(result.finish_reason == ai::FinishReason::STOP);
    CHECK(result.metadata.count(ai::MetadataKeys::ESTIMATED_TOKENS) > 0);
  }

  TEST_CASE("Streaming generation delivers content via callback") {
    auto tg = std::make_shared<FakeTG>();
    StreamState state;
    auto callback = std::make_shared<SimpleCallback>(&state);
    ai::ExecutionSettings exec;

    tg->run_generation_streaming("hello", exec, callback);

    std::unique_lock<std::mutex> lock(state.mtx);
    state.cv.wait_for(lock, std::chrono::seconds(1),
                      [&] { return state.done.load(); });

    CHECK(state.done);
    CHECK(state.text == "Response to: hello");
  }
}
