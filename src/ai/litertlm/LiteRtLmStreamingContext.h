#pragma once

#include <com/cortexswarm/cortexkernel/core/StreamingListener.h>

#ifdef CK_WITH_LITERTLM

#include "runtime/conversation/io_types.h"

#include <absl/status/status.h>
#include <absl/status/statusor.h>

#include <atomic>
#include <cstdint>
#include <functional>
#include <memory>
#include <string>

namespace cortexkernel::litertlm {

// Manages the lifecycle of one streaming inference call.
// Created per run_completion_streaming call; destroyed after on_complete or
// on_error fires. Thread-safe: on_litert_chunk and cancel may be called
// concurrently from any thread.
//
// Exactly-once guarantee: on_complete or on_error fires exactly once even if
// LiteRT-LM fires multiple terminal signals or WaitUntilDone races the
// empty-message callback.
class LiteRtLmStreamingContext {
 public:
  explicit LiteRtLmStreamingContext(
      std::shared_ptr<com::cortexswarm::cortexkernel::core::StreamingListener> listener);

  // Called by the SendMessageAsync callback (LiteRT-LM internal thread).
  void on_litert_chunk(absl::StatusOr<::litert::lm::Message> chunk);

  // Called after WaitUntilDone returns (background thread).
  // Fires on_error on non-ok status; fires on_complete as safety-net if not
  // already terminated (handles race where empty-message signal was missed).
  void on_wait_complete(absl::Status wait_status);

  // Best-effort cancellation — fires on_error, ignores subsequent chunks.
  // Safe to call from any thread.
  void cancel();

  bool is_cancelled() const noexcept;
  bool is_terminated() const noexcept;

  // Called exactly once, just before listener_->on_complete/on_error fires.
  // Intended for the session to clear streaming_active_ before Kotlin/Swift
  // wakes from its latch, eliminating the "streaming already in progress" race
  // when the tool-call loop immediately starts the next streaming call.
  // The fn is invoked from whichever thread fires first (chunk callback or
  // on_wait_complete), so it must be thread-safe.
  void set_pre_terminate_fn(std::function<void()> fn);

  // Enables think-block filtering. When set, all delta text is buffered instead
  // of forwarded immediately. On fire_complete() the accumulated text has think
  // blocks stripped and is emitted as a content chunk before on_complete fires.
  // Must be called before SendMessageAsync (no chunks in flight).
  void setThinkFilter(std::string startToken, std::string endToken);

 private:
  void fire_complete();
  void fire_error(const std::string& message);

  std::shared_ptr<com::cortexswarm::cortexkernel::core::StreamingListener> listener_;
  std::atomic<bool> terminated_{false};
  std::atomic<bool> cancelled_{false};
  std::atomic<int32_t> chunk_index_{0};
  std::function<void()> pre_terminate_fn_;
  std::string think_start_;
  std::string think_end_;
  std::string accumulated_text_;
};

}  // namespace cortexkernel::litertlm

#endif  // CK_WITH_LITERTLM
