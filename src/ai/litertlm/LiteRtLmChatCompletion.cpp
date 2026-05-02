#include "LiteRtLmChatCompletion.h"

#include <com/cortexswarm/cortexkernel/core/ChatRole.h>
#include <com/cortexswarm/cortexkernel/core/FinishReason.h>
#include <com/cortexswarm/cortexkernel/core/StreamingListener.h>

#include <iostream>

#ifdef CK_WITH_LITERTLM
#include "LiteRtLmChatSession.h"
#include "LiteRtLmMultimodalMapping.h"
#endif

namespace {
const char* acceleratorName(
    com::cortexswarm::cortexkernel::ai::litertlm::LiteRtLmAccelerator acc) {
  using Acc = com::cortexswarm::cortexkernel::ai::litertlm::LiteRtLmAccelerator;
  switch (acc) {
    case Acc::CPU:  return "CPU";
    case Acc::GPU:  return "GPU";
    case Acc::NPU:  return "NPU";
    case Acc::AUTO: return "AUTO";
  }
  return "UNKNOWN";
}
}  // namespace

namespace cortexkernel::litertlm {

LiteRtLmChatCompletion::LiteRtLmChatCompletion(const Config& config) : config_(config) {
#ifdef CK_WITH_LITERTLM
  engine_ = std::make_shared<LiteRtLmEngine>(config.engineConfig);
  session_ = std::make_shared<LiteRtLmChatSession>(engine_);
#endif
}

#ifdef CK_WITH_LITERTLM
LiteRtLmChatCompletion::LiteRtLmChatCompletion(
    const Config& config, std::shared_ptr<LiteRtLmEngine> engine)
    : config_(config), engine_(std::move(engine)) {
  session_ = std::make_shared<LiteRtLmChatSession>(engine_);
}
#endif

std::string LiteRtLmChatCompletion::fetch_model_id() { return config_.modelId; }

// Prefer fetchModelInfo() for the complete diagnostic attribute set.
// This method is retained for backward compatibility.
std::unordered_map<std::string, std::string> LiteRtLmChatCompletion::fetch_attributes() {
#ifdef CK_WITH_LITERTLM
  const bool vision = engine_->visionAvailable();
  const bool audio  = engine_->audioAvailable();
  return {{"streaming_capability", "TOKEN"},
          {"supports_vision",  vision ? "true" : "false"},
          {"supports_audio",   audio  ? "true" : "false"},
          {"visionAvailable",  vision ? "true" : "false"},
          {"audioAvailable",   audio  ? "true" : "false"},
          {"multimodal",      (vision || audio) ? "true" : "false"},
          {"accelerator",      acceleratorName(config_.engineConfig.accelerator)},
          {"connector",        "LiteRtLmChatCompletion"}};
#else
  return {{"streaming_capability", "TOKEN"},
          {"supports_vision",  "false"},
          {"supports_audio",   "false"},
          {"visionAvailable",  "false"},
          {"audioAvailable",   "false"},
          {"multimodal",       "false"},
          {"connector",        "LiteRtLmChatCompletion"}};
#endif
}

com::cortexswarm::cortexkernel::core::InferenceResult LiteRtLmChatCompletion::run_completion(
    const std::vector<com::cortexswarm::cortexkernel::core::ChatMessage>& history,
    const com::cortexswarm::cortexkernel::core::ExecutionSettings& settings) {
#ifndef CK_WITH_LITERTLM
  (void)history;
  (void)settings;
  return errorResult("LiteRT-LM not compiled in");
#else
  if (history.empty()) {
    return errorResult("history must not be empty");
  }
  if (history.back().role == com::cortexswarm::cortexkernel::core::ChatRole::SYSTEM) {
    return errorResult("last message must not be SYSTEM role");
  }
  if (auto err = validateMultimodalSupport(history); err.has_value()) {
    return *err;
  }
  return session_->run_completion(history, settings);
#endif
}

void LiteRtLmChatCompletion::run_completion_streaming(
    const std::vector<com::cortexswarm::cortexkernel::core::ChatMessage>& history,
    const com::cortexswarm::cortexkernel::core::ExecutionSettings& settings,
    const std::shared_ptr<com::cortexswarm::cortexkernel::core::StreamingListener>& listener) {
#ifndef CK_WITH_LITERTLM
  (void)history;
  (void)settings;
  listener->on_error("LiteRT-LM not compiled in");
#else
  namespace core = com::cortexswarm::cortexkernel::core;
  if (history.empty()) {
    listener->on_error("history must not be empty");
    return;
  }
  if (history.back().role == core::ChatRole::SYSTEM) {
    listener->on_error("last message must not be SYSTEM role");
    return;
  }
  if (auto err = validateMultimodalSupport(history); err.has_value()) {
    auto it = err->metadata.find("error");
    listener->on_error(it != err->metadata.end() ? it->second : "multimodal validation failed");
    return;
  }
  session_->run_completion_streaming(history, settings, listener);
#endif
}

com::cortexswarm::cortexkernel::core::ModelInfo LiteRtLmChatCompletion::fetch_model_info() {
  com::cortexswarm::cortexkernel::core::ModelInfo info;
  info.model_id = config_.modelId;
#ifdef CK_WITH_LITERTLM
  const bool vision = engine_->visionAvailable();
  const bool audio = engine_->audioAvailable();
  std::string tier;
  switch (engine_->creationTier()) {
    case EngineCreationTier::REQUESTED:      tier = "requested (Tier 1)";      break;
    case EngineCreationTier::CPU_MODALITIES: tier = "CPU modalities (Tier 2)"; break;
    case EngineCreationTier::TEXT_ONLY:      tier = "text-only (Tier 3)";      break;
  }
  info.attributes = {
      {"streaming_capability", "TOKEN"},
      {"supports_vision", vision ? "true" : "false"},
      {"supports_audio", audio ? "true" : "false"},
      {"visionAvailable", vision ? "true" : "false"},
      {"audioAvailable", audio ? "true" : "false"},
      {"multimodal", (vision || audio) ? "true" : "false"},
      {"backendTier", tier},
      {"probeRan", engine_->probeActuallyRan() ? "true" : "false"},
      {"accelerator", acceleratorName(config_.engineConfig.accelerator)},
      {"connector", "LiteRtLmChatCompletion"},
  };
#else
  info.attributes = {
      {"streaming_capability", "TOKEN"},
      {"supports_vision", "false"},
      {"supports_audio", "false"},
      {"multimodal", "false"},
      {"backendTier", "stub"},
  };
#endif
  return info;
}

com::cortexswarm::cortexkernel::core::InferenceResult LiteRtLmChatCompletion::errorResult(
    const std::string& message) {
  std::cerr << "[LiteRtLm] " << message << "\n";
  com::cortexswarm::cortexkernel::core::InferenceResult result;
  result.finish_reason = com::cortexswarm::cortexkernel::core::FinishReason::OTHER;
  result.metadata["error"] = message;
  return result;
}

#ifdef CK_WITH_LITERTLM
std::optional<com::cortexswarm::cortexkernel::core::InferenceResult>
LiteRtLmChatCompletion::validateMultimodalSupport(
    const std::vector<com::cortexswarm::cortexkernel::core::ChatMessage>& history) const {
  // Use actual post-fallback availability when the engine is loaded;
  // falls back to config intent while the engine is still initializing.
  const bool vision_ok = engine_->visionAvailable();
  const bool audio_ok = engine_->audioAvailable();

  const char* tier = "unknown tier";
  switch (engine_->creationTier()) {
    case EngineCreationTier::REQUESTED:      tier = "Tier 1 (requested)";    break;
    case EngineCreationTier::CPU_MODALITIES: tier = "Tier 2 (CPU)";          break;
    case EngineCreationTier::TEXT_ONLY:      tier = "Tier 3 (text-only)";    break;
  }

  for (const auto& msg : history) {
    if (LiteRtLmMultimodalMapping::containsImage(msg.parts) && !vision_ok) {
      const bool was_requested = config_.engineConfig.enableVision;
      return errorResult(was_requested
          ? std::string("Message contains IMAGE content but vision executor is unavailable on "
              "this device (current backend: ") + tier + "). Engine creation fell back due to "
              "GPU/backend failure. Check device GPU/OpenCL support."
          : "Message contains IMAGE content but connector was created with "
            "enableVision=false. Recreate with LiteRtLmSettings(enableVision=true).");
    }
    if (LiteRtLmMultimodalMapping::containsAudio(msg.parts) && !audio_ok) {
      const bool was_requested = config_.engineConfig.enableAudio;
      return errorResult(was_requested
          ? std::string("Message contains AUDIO content but audio executor is unavailable on "
              "this device (current backend: ") + tier + "). Engine creation fell back due to "
              "backend failure."
          : "Message contains AUDIO content but connector was created with "
            "enableAudio=false. Recreate with LiteRtLmSettings(enableAudio=true).");
    }
    // WAV format check — runs regardless of audio_ok so callers with a working
    // audio engine still get a clear error instead of an opaque LiteRT-LM decode failure.
    for (const auto& part : msg.parts) {
      if (auto err = LiteRtLmMultimodalMapping::validateWavFormat(part)) {
        return errorResult(*err);
      }
    }
  }
  return std::nullopt;
}
#endif

}  // namespace cortexkernel::litertlm
