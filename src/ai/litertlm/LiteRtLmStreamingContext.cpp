#include "LiteRtLmStreamingContext.h"

#ifdef CK_WITH_LITERTLM

#include <cortexkernel/core/ai/FinishReason.h>
#include <cortexkernel/core/ai/JsonKeys.h>
#include <cortexkernel/core/ai/MetadataKeys.h>
#include <cortexkernel/core/ai/StreamingChunk.h>
#include <cortexkernel/core/ai/ToolCallChunk.h>

#include "LiteRtLmChatMapping.h"
#include "ai/runtime/host/RuntimeHost.h"
#include "ai/runtime/telemetry/TelemetryManager.h"

#include <nlohmann/json.hpp>

#include "absl/status/status.h"
#include "absl/status/statusor.h"

namespace cortexkernel::litertlm {

namespace ai = ::cortexkernel::core::ai;
namespace runtime = ::cortexkernel::ai::runtime;

LiteRtLmStreamingContext::LiteRtLmStreamingContext(
    std::shared_ptr<ai::StreamingCallback> listener)
    : listener_(std::move(listener)) {}

void LiteRtLmStreamingContext::emit_chunk(ai::StreamingChunk chunk) {
  std::shared_ptr<ai::StreamingCallback> listener;
  {
    std::lock_guard<std::mutex> lock(listener_mutex_);
    if (terminated_) {
      return;
    }
    listener = listener_;
  }
  if (listener) {
    listener->on_chunk(std::move(chunk));
  }
}

void LiteRtLmStreamingContext::on_litert_chunk_json(const std::string& json) {
  on_litert_chunk(::litert::lm::Message::parse(json));
}

void LiteRtLmStreamingContext::on_litert_error(absl::Status status) {
  if (terminated_.load() || cancelled_.load()) {
    return;
  }
  if (!status.ok()) {
    fire_error(std::string(status.message()));
  }
}

void LiteRtLmStreamingContext::on_litert_chunk(
    absl::StatusOr<::litert::lm::Message> chunk) {
  if (terminated_.load() || cancelled_.load()) {
    return;
  }

  if (!chunk.ok()) {
    fire_error(std::string(chunk.status().message()));
    return;
  }

  if (chunk->empty()) {
    fire_complete();
    return;
  }

  if (!first_token_received_) {
    first_token_received_ = true;
    auto now = std::chrono::steady_clock::now();
    auto ttft = std::chrono::duration_cast<std::chrono::milliseconds>(now - start_time_);
    runtime::RuntimeHost::instance().telemetry().record_ttft(ttft);
  }
  total_tokens_++;

  if (chunk->contains(ai::JsonKeys::TOOL_CALLS) &&
      (*chunk)[ai::JsonKeys::TOOL_CALLS].is_array() &&
      !(*chunk)[ai::JsonKeys::TOOL_CALLS].empty()) {
    const auto tool_calls = extractToolCallsFromWireMessage(*chunk);
    int tc_idx = 0;
    for (const auto& tc : tool_calls) {
      ai::StreamingChunk tool_chunk;
      tool_chunk.text = "";
      tool_chunk.index = chunk_index_++;
      std::string args = "{}";
      if (!tc.arguments.empty()) {
        nlohmann::ordered_json args_json = nlohmann::ordered_json::object();
        for (const auto& [key, value] : tc.arguments) {
          args_json[key] = value;
        }
        args = args_json.dump();
      }
      tool_chunk.tool_call_chunk =
          ai::ToolCallChunk{tc_idx, tc.id, tc.name, args};
      emit_chunk(std::move(tool_chunk));
      ++tc_idx;
    }

    ai::StreamingChunk terminal;
    terminal.text = "";
    terminal.index = chunk_index_++;
    terminal.finish_reason = ai::FinishReason::TOOL_CALL;
    terminal.metadata[ai::MetadataKeys::LITERT_WIRE_MESSAGE] = chunk->dump();
    emit_chunk(std::move(terminal));
    fire_complete();
    return;
  }

  ai::StreamingChunk out;
  out.text = extractTextContent(*chunk);
  out.index = chunk_index_++;
  emit_chunk(std::move(out));
}

void LiteRtLmStreamingContext::on_wait_complete(absl::Status wait_status) {
  auto invoke_pre_terminate = [this]() {
    if (pre_terminate_fn_) {
      pre_terminate_fn_();
      pre_terminate_fn_ = nullptr;
    }
  };

  if (terminated_.load()) {
    invoke_pre_terminate();
    return;
  }

  if (!wait_status.ok()) {
    if (absl::IsCancelled(wait_status)) {
      cancel();
    } else {
      fire_error(std::string(wait_status.message()));
    }
    return;
  }

  fire_complete();
}

void LiteRtLmStreamingContext::cancel() {
  if (terminated_.exchange(true)) {
    return;
  }
  cancelled_ = true;
  fire_cancelled();
}

bool LiteRtLmStreamingContext::is_cancelled() const noexcept {
  return cancelled_.load();
}

bool LiteRtLmStreamingContext::is_terminated() const noexcept {
  return terminated_.load();
}

void LiteRtLmStreamingContext::set_pre_terminate_fn(std::function<void()> fn) {
  pre_terminate_fn_ = std::move(fn);
}

void LiteRtLmStreamingContext::fire_complete() {
  if (terminated_.exchange(true)) {
    return;
  }

  if (total_tokens_ > 0) {
    auto now = std::chrono::steady_clock::now();
    auto total_ms = std::chrono::duration_cast<std::chrono::milliseconds>(now - start_time_).count();
    if (total_ms > 0) {
      double tps = static_cast<double>(total_tokens_) / (total_ms / 1000.0);
      runtime::RuntimeHost::instance().telemetry().record_tps(tps);
    }
  }

  if (pre_terminate_fn_) {
    pre_terminate_fn_();
  }
  std::shared_ptr<ai::StreamingCallback> listener;
  {
    std::lock_guard<std::mutex> lock(listener_mutex_);
    listener = listener_;
  }
  if (listener) {
    listener->on_complete(std::nullopt);
  }
}

void LiteRtLmStreamingContext::fire_cancelled() {
  if (pre_terminate_fn_) {
    pre_terminate_fn_();
  }

  std::shared_ptr<ai::StreamingCallback> listener;
  ai::StreamingChunk terminal;
  terminal.index = chunk_index_++;
  terminal.finish_reason = ai::FinishReason::CANCELLED;
  {
    std::lock_guard<std::mutex> lock(listener_mutex_);
    listener = listener_;
  }
  if (listener) {
    listener->on_chunk(terminal);
    listener->on_error("streaming cancelled");
  }
}

void LiteRtLmStreamingContext::fire_error(const std::string& message) {
  if (terminated_.exchange(true)) {
    return;
  }

  runtime::RuntimeHost::instance().gpuHealth().recordInferenceGpuFailure(message);

  if (pre_terminate_fn_) {
    pre_terminate_fn_();
  }

  std::shared_ptr<ai::StreamingCallback> listener;
  {
    std::lock_guard<std::mutex> lock(listener_mutex_);
    listener = listener_;
  }
  if (listener) {
    listener->on_error(message);
  }
}

}  // namespace cortexkernel::litertlm

#endif  // CK_WITH_LITERTLM
