#include "LiteRtLmStreamingContext.h"

#ifdef CK_WITH_LITERTLM

#include "LiteRtLmChatMapping.h"
#include "LiteRtLmGpuHealthState.h"

#include <cortexkernel/core/FinishReason.h>
#include <cortexkernel/core/StreamChunk.h>
#include <cortexkernel/core/ToolCallChunk.h>

namespace cortexkernel::litertlm {

LiteRtLmStreamingContext::LiteRtLmStreamingContext(
    std::shared_ptr<cortexkernel::core::StreamingListener> listener)
    : listener_(std::move(listener)) {}

void LiteRtLmStreamingContext::on_litert_chunk(
    absl::StatusOr<::litert::lm::Message> chunk) {
  if (terminated_.load() || cancelled_.load()) return;

  if (!chunk.ok()) {
    fire_error(std::string(chunk.status().message()));
    return;
  }

  // Empty message = completion signal from LiteRT-LM
  if (chunk->empty()) {
    fire_complete();
    return;
  }

  // Assembled message with tool_calls → emit one ToolCallChunk per call then complete
  if (chunk->contains("tool_calls") && !(*chunk)["tool_calls"].empty()) {
    namespace core = cortexkernel::core;
    int tcIdx = 0;
    for (const auto& Tc : (*chunk)["tool_calls"]) {
      const auto& Fn = Tc.contains("function") ? Tc["function"] : Tc;
      std::string name = Fn.value("name", "");
      std::string id = Tc.value("id", "call_" + name + "_" + std::to_string(tcIdx));
      std::string args = Fn.contains("arguments") ? Fn["arguments"].dump() : "{}";

      core::ToolCallChunk tcc{tcIdx, id, name, std::move(args)};
      core::StreamChunk sc;
      sc.text = "";
      sc.index = chunk_index_.fetch_add(1);
      sc.tool_call_chunk = std::move(tcc);
      listener_->on_chunk(sc);
      ++tcIdx;
    }
    // Final terminating chunk signals TOOL_CALL finish reason
    core::StreamChunk terminal;
    terminal.text = "";
    terminal.index = chunk_index_.fetch_add(1);
    terminal.finish_reason = core::FinishReason::TOOL_CALL;
    listener_->on_chunk(terminal);
    fire_complete();
    return;
  }

  // Extract delta text — delegates to shared extractTextContent
  std::string delta;
  if (chunk->contains("content")) {
    delta = extractTextContent((*chunk)["content"]);
  }

  namespace core = cortexkernel::core;
  core::StreamChunk sc{std::move(delta), chunk_index_.fetch_add(1), {}};
  listener_->on_chunk(sc);
}

void LiteRtLmStreamingContext::on_wait_complete(absl::Status wait_status) {
  if (terminated_.load()) return;

  if (!wait_status.ok()) {
    fire_error("streaming wait: " + std::string(wait_status.message()));
    return;
  }

  // Safety-net: WaitUntilDone ok but completion signal was not yet received
  fire_complete();
}

void LiteRtLmStreamingContext::cancel() {
  cancelled_.store(true);
  fire_cancelled();
}

void LiteRtLmStreamingContext::fire_cancelled() {
  bool expected = false;
  if (!terminated_.compare_exchange_strong(expected, true)) return;
  // Emit a terminal CANCELLED chunk so SDK can observe FinishReason without
  // string-matching the subsequent on_error message.
  namespace core = cortexkernel::core;
  core::StreamChunk terminal;
  terminal.text = "";
  terminal.index = chunk_index_.fetch_add(1);
  terminal.finish_reason = core::FinishReason::CANCELLED;
  listener_->on_chunk(terminal);
  if (pre_terminate_fn_) pre_terminate_fn_();
  listener_->on_error("streaming cancelled");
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
  bool expected = false;
  if (!terminated_.compare_exchange_strong(expected, true)) return;
  if (pre_terminate_fn_) pre_terminate_fn_();
  listener_->on_complete(std::nullopt);
}

void LiteRtLmStreamingContext::fire_error(const std::string& message) {
  bool expected = false;
  if (!terminated_.compare_exchange_strong(expected, true)) return;
  processGpuHealthState().recordInferenceGpuFailure(message);
  if (pre_terminate_fn_) pre_terminate_fn_();
  listener_->on_error(message);
}

}  // namespace cortexkernel::litertlm

#endif  // CK_WITH_LITERTLM
