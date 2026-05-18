#pragma once

#include <cortexkernel/core/FinishReason.h>
#include <cortexkernel/core/StreamChunk.h>
#include <cortexkernel/core/StreamingListener.h>
#include <cortexkernel/core/TokenUsage.h>

#include <atomic>
#include <chrono>
#include <future>
#include <mutex>
#include <optional>
#include <string>
#include <vector>

namespace TestUtil {

// Reusable fake for unit and component tests that assert on chunk/terminal counts.
// Fields are public for direct assertion in test bodies.
// chunks and last_error are not synchronized — safe only when on_chunk / on_error
// are called from one thread at a time (guaranteed by LiteRtLmStreamingContext CAS
// for unit tests, and by the happens-before from waitForTerminal() for integration tests).
// waitForTerminal() blocks until exactly one of on_complete or on_error fires.
struct CountingStreamingListener final
    : public ::cortexkernel::core::StreamingListener {
  std::vector<std::string> chunks;
  std::atomic<int> chunk_count{0};
  std::atomic<int> complete_count{0};
  std::atomic<int> error_count{0};
  std::string last_error;
  // finish_reason of the last received chunk (nullopt if no chunks received).
  std::optional<::cortexkernel::core::FinishReason> last_finish_reason;

 private:
  std::once_flag terminal_once_;
  std::promise<void> terminal_promise_;

 public:
  void on_chunk(const ::cortexkernel::core::StreamChunk& chunk) override {
    chunks.push_back(chunk.text);
    ++chunk_count;
    if (chunk.finish_reason.has_value()) {
      last_finish_reason = chunk.finish_reason;
    }
  }
  void on_complete(const std::optional<::cortexkernel::core::TokenUsage>&)
      override {
    ++complete_count;
    std::call_once(terminal_once_, [this] { terminal_promise_.set_value(); });
  }
  void on_error(const std::string& message) override {
    last_error = message;
    ++error_count;
    std::call_once(terminal_once_, [this] { terminal_promise_.set_value(); });
  }

  // Blocks until on_complete or on_error fires (exactly once), or until timeout.
  // Returns true if a terminal event fired within the timeout.
  // May only be called once per listener instance.
  bool waitForTerminal(std::chrono::milliseconds timeout = std::chrono::milliseconds{5000}) {
    return terminal_promise_.get_future().wait_for(timeout) == std::future_status::ready;
  }

  // Returns concatenation of all received chunk texts in delivery order.
  std::string concatenated() const {
    std::string result;
    for (const auto& c : chunks) result += c;
    return result;
  }
};

}  // namespace TestUtil
