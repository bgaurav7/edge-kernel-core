#include "LiteRtLmStreamingContext.h"

#ifdef LITEKERNEL_WITH_LITERTLM

#include <litekernel/core/ai/FinishReason.h>
#include <litekernel/core/ai/JsonKeys.h>
#include <litekernel/core/ai/StreamingChunk.h>
#include <litekernel/core/ai/ToolCallChunk.h>

#include "LiteRtLmChatMapping.h"
#include "LiteRtLmGpuHealthState.h"

#include <nlohmann/json.hpp>

#include "absl/status/status.h"
#include "absl/status/statusor.h"

namespace litekernel::litertlm {

namespace ai = ::litekernel::core::ai;

namespace {

using ai::JsonKeys;

std::string toolCallArgumentsJson(const nlohmann::ordered_json& fn) {
  if (!fn.contains(JsonKeys::ARGUMENTS)) {
    return "{}";
  }
  const auto& args = fn[JsonKeys::ARGUMENTS];
  if (args.is_string()) {
    return args.get<std::string>();
  }
  return args.dump();
}

}  // namespace

LiteRtLmStreamingContext::LiteRtLmStreamingContext(
    std::shared_ptr<ai::StreamingCallback> listener)
    : listener_(std::move(listener)) {}

void LiteRtLmStreamingContext::emit_chunk(ai::StreamingChunk chunk) {
  std::lock_guard<std::mutex> lock(listener_mutex_);
  if (terminated_) {
    return;
  }
  if (listener_) {
    listener_->on_chunk(std::move(chunk));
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

  if (chunk->contains(JsonKeys::TOOL_CALLS) &&
      (*chunk)[JsonKeys::TOOL_CALLS].is_array() &&
      !(*chunk)[JsonKeys::TOOL_CALLS].empty()) {
    int tc_idx = 0;
    for (const auto& tc_json : (*chunk)[JsonKeys::TOOL_CALLS]) {
      const auto& fn = tc_json.contains(JsonKeys::FUNCTION)
                           ? tc_json[JsonKeys::FUNCTION]
                           : tc_json;
      const std::string name = fn.value(JsonKeys::NAME, "");
      const std::string id =
          tc_json.contains(JsonKeys::ID) && tc_json[JsonKeys::ID].is_string()
              ? tc_json[JsonKeys::ID].get<std::string>()
              : "call_" + name + "_" + std::to_string(tc_idx);

      ai::StreamingChunk tool_chunk;
      tool_chunk.text = "";
      tool_chunk.index = chunk_index_++;
      tool_chunk.tool_call_chunk =
          ai::ToolCallChunk{tc_idx, id, name, toolCallArgumentsJson(fn)};
      emit_chunk(std::move(tool_chunk));
      ++tc_idx;
    }

    ai::StreamingChunk terminal;
    terminal.text = "";
    terminal.index = chunk_index_++;
    terminal.finish_reason = ai::FinishReason::TOOL_CALL;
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
  if (terminated_.load()) {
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

  if (pre_terminate_fn_) {
    pre_terminate_fn_();
  }

  std::lock_guard<std::mutex> lock(listener_mutex_);
  if (listener_) {
    listener_->on_complete(std::nullopt);
  }
}

void LiteRtLmStreamingContext::fire_cancelled() {
  if (pre_terminate_fn_) {
    pre_terminate_fn_();
  }

  std::lock_guard<std::mutex> lock(listener_mutex_);
  if (listener_) {
    ai::StreamingChunk terminal;
    terminal.index = chunk_index_++;
    terminal.finish_reason = ai::FinishReason::CANCELLED;
    listener_->on_chunk(terminal);
    listener_->on_error("streaming cancelled");
  }
}

void LiteRtLmStreamingContext::fire_error(const std::string& message) {
  if (terminated_.exchange(true)) {
    return;
  }

  processGpuHealthState().recordInferenceGpuFailure(message);

  if (pre_terminate_fn_) {
    pre_terminate_fn_();
  }

  std::lock_guard<std::mutex> lock(listener_mutex_);
  if (listener_) {
    listener_->on_error(message);
  }
}

}  // namespace litekernel::litertlm

#endif  // LITEKERNEL_WITH_LITERTLM
