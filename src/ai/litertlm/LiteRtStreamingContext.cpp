#include "LiteRtStreamingContext.h"

#ifdef CK_WITH_LITERTLM

#include <com/cortexswarm/cortexkernel/core/FinishReason.h>
#include <com/cortexswarm/cortexkernel/core/StreamChunk.h>

namespace cortexkernel::litertlm {

LiteRtStreamingContext::LiteRtStreamingContext(
    std::shared_ptr<com::cortexswarm::cortexkernel::core::StreamingListener> listener)
    : listener_(std::move(listener)) {}

void LiteRtStreamingContext::on_litert_chunk(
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

  // Extract delta text — same logic as MessageToInferenceResult
  std::string delta;
  if (chunk->contains("content")) {
    const auto& content = (*chunk)["content"];
    if (content.is_string()) {
      delta = content.get<std::string>();
    } else if (content.is_array()) {
      for (const auto& part : content) {
        if (part.value("type", "") == "text") {
          delta += part.value("text", "");
        }
      }
    }
  }

  namespace core = com::cortexswarm::cortexkernel::core;
  core::StreamChunk sc{std::move(delta), chunk_index_.fetch_add(1), {}};
  listener_->on_chunk(sc);
}

void LiteRtStreamingContext::on_wait_complete(absl::Status wait_status) {
  if (terminated_.load()) return;

  if (!wait_status.ok()) {
    fire_error("streaming wait: " + std::string(wait_status.message()));
    return;
  }

  // Safety-net: WaitUntilDone ok but completion signal was not yet received
  fire_complete();
}

void LiteRtStreamingContext::cancel() {
  cancelled_.store(true);
  fire_error("streaming cancelled");
}

bool LiteRtStreamingContext::is_cancelled() const noexcept {
  return cancelled_.load();
}

bool LiteRtStreamingContext::is_terminated() const noexcept {
  return terminated_.load();
}

void LiteRtStreamingContext::fire_complete() {
  bool expected = false;
  if (!terminated_.compare_exchange_strong(expected, true)) return;
  listener_->on_complete(std::nullopt);
}

void LiteRtStreamingContext::fire_error(const std::string& message) {
  bool expected = false;
  if (!terminated_.compare_exchange_strong(expected, true)) return;
  listener_->on_error(message);
}

}  // namespace cortexkernel::litertlm

#endif  // CK_WITH_LITERTLM
