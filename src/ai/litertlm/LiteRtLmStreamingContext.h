#pragma once

#include <edgekernel/core/ai/StreamingCallback.h>

#ifdef EDGEKERNEL_WITH_LITERTLM

#include <absl/status/status.h>
#include <absl/status/statusor.h>

#include <atomic>
#include <chrono>
#include <cstdint>
#include <functional>
#include <memory>
#include <mutex>
#include <string>

#include "runtime/conversation/io_types.h"

namespace edgekernel::litertlm {

namespace ai = ::edgekernel::core::ai;
// Manages the lifecycle of one streaming inference call.
// Created per run_completion_streaming call; destroyed after on_complete or
// on_error fires. Thread-safe: on_litert_chunk and cancel may be called
// concurrently from any thread.
//
// TODO(runtime-extraction): Extract to
// edgekernel::ai::runtime::StreamingContext ADR:
// edge-kernel/docs/adrs/001-runtime-extraction.md Owner: runtime
// (streaming/cancellation) Streaming control and cancellation are runtime
// concepts. Exactly-once guarantee: on_complete or on_error fires exactly once
// even if
class LiteRtLmStreamingContext {
 public:
  explicit LiteRtLmStreamingContext(
      std::shared_ptr<ai::StreamingCallback> listener);

  // Called by the SendMessageAsync callback (LiteRT-LM internal thread).
  void on_litert_chunk(absl::StatusOr<::litert::lm::Message> chunk);
  void on_litert_chunk_json(const std::string& json);
  void on_litert_error(absl::Status status);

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

  friend class LiteRtLmChatSession;

 private:
  void emit_chunk(ai::StreamingChunk chunk);
  void run_pre_terminate();
  void fire_complete();
  void fire_cancelled();
  void fire_error(const std::string& message);

  std::shared_ptr<ai::StreamingCallback> listener_;
  std::atomic<bool> terminated_{false};
  std::atomic<bool> cancelled_{false};
  std::atomic<int32_t> chunk_index_{0};
  std::function<void()> pre_terminate_fn_;
  std::mutex listener_mutex_;

  std::chrono::steady_clock::time_point start_time_ =
      std::chrono::steady_clock::now();
  bool first_token_received_ = false;
  int32_t total_tokens_ = 0;
};

}  // namespace edgekernel::litertlm

#endif  // EDGEKERNEL_WITH_LITERTLM
