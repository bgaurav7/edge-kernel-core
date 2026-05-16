#include "LiteRtLmChatCompletion.h"

#include <com/cortexswarm/cortexkernel/core/ChatRole.h>
#include <com/cortexswarm/cortexkernel/core/FinishReason.h>
#include <com/cortexswarm/cortexkernel/core/StreamChunk.h>
#include <com/cortexswarm/cortexkernel/core/StreamingListener.h>

#include <iostream>

#ifdef CK_WITH_LITERTLM
#include "LiteRtLmChatSession.h"
#include "LiteRtLmGpuHealthState.h"
#include "LiteRtLmHistoryTruncator.h"
#include "LiteRtLmMultimodalMapping.h"
#include "LiteRtLmTokenEstimator.h"
#include "absl/log/log.h"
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
          {"multimodal",      (vision || audio) ? "true" : "false"},
          {"accelerator",      acceleratorName(config_.engineConfig.accelerator)},
          {"gpu_incompatible_environment",
           processGpuHealthState().isGpuPoisoned() ? "true" : "false"},
          {"connector",        "LiteRtLmChatCompletion"}};
#else
  return {{"streaming_capability", "TOKEN"},
          {"supports_vision",  "false"},
          {"supports_audio",   "false"},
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
  // Determine actual modality availability after load-time fallback.
  // visionAvailable()/audioAvailable() return configDefault while the engine is
  // loading; reading the flags atomically while holding a lease (ensureLoadedModalities)
  // gives the definitive post-fallback value and eliminates the TOCTOU between
  // load-complete and the availability query.
  bool visionOk = config_.engineConfig.enableVision;
  bool audioOk  = config_.engineConfig.enableAudio;
  if (visionOk || audioOk) {
    auto mods = engine_->ensureLoadedModalities();
    if (!mods.ok()) return errorResult(std::string(mods.status().message()));
    visionOk = mods->first;
    audioOk  = mods->second;
  }
  auto validation = stripUnavailableModalities(history, visionOk, audioOk);
  if (validation.error.has_value()) {
    return *validation.error;
  }

  std::vector<com::cortexswarm::cortexkernel::core::ChatMessage> effective_history =
      std::move(validation.history);
  std::unordered_map<std::string, std::string> combined_meta = std::move(validation.meta);
  if (auto err = applyBudgetPolicy(effective_history, combined_meta); err.has_value()) {
    return *err;
  }

  auto result = session_->run_completion(effective_history, settings);
  for (const auto& kv : combined_meta) {
    result.metadata[kv.first] = kv.second;
  }
  return result;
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
  bool visionOk = config_.engineConfig.enableVision;
  bool audioOk  = config_.engineConfig.enableAudio;
  if (visionOk || audioOk) {
    auto mods = engine_->ensureLoadedModalities();
    if (!mods.ok()) {
      listener->on_error(std::string(mods.status().message()));
      return;
    }
    visionOk = mods->first;
    audioOk  = mods->second;
  }
  auto validation = stripUnavailableModalities(history, visionOk, audioOk);
  if (validation.error.has_value()) {
    auto it = validation.error->metadata.find("error");
    listener->on_error(it != validation.error->metadata.end() ? it->second
                                                               : "multimodal validation failed");
    return;
  }

  std::vector<core::ChatMessage> effective_history = std::move(validation.history);
  std::unordered_map<std::string, std::string> combined_meta = std::move(validation.meta);
  if (auto err = applyBudgetPolicy(effective_history, combined_meta); err.has_value()) {
    auto it = err->metadata.find("error");
    listener->on_error(it != err->metadata.end() ? it->second : "KV cache budget exceeded");
    return;
  }

  // Surface stripping + truncation metadata as a header chunk before streaming starts.
  if (!combined_meta.empty()) {
    core::StreamChunk header_chunk;
    header_chunk.text = "";
    header_chunk.index = 0;
    header_chunk.metadata = std::move(combined_meta);
    listener->on_chunk(header_chunk);
  }

  session_->run_completion_streaming(effective_history, settings, listener);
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
    case EngineCreationTier::REQUESTED:      tier = "requested";    break;
    case EngineCreationTier::CPU_MODALITIES: tier = "cpu_fallback"; break;
    case EngineCreationTier::TEXT_ONLY:      tier = "text_only";    break;
  }
  const auto caps = engine_->modelCapabilities();
  auto detectedFamily = config_.engineConfig.modelFamily;
  if (detectedFamily == LiteRtLmModelFamily::AUTO) {
    detectedFamily = detectModelFamily(config_.engineConfig.modelPath);
  }
  std::string thinkingFmt;
  switch (detectedFamily) {
    case LiteRtLmModelFamily::DEEPSEEK_R1:
    case LiteRtLmModelFamily::QWEN3:
    case LiteRtLmModelFamily::SMOLLM3:     thinkingFmt = "standard_think"; break;
    default:                               thinkingFmt = "none";           break;
  }
  info.attributes = {
      {"streaming_capability", "TOKEN"},
      {"supports_vision", vision ? "true" : "false"},
      {"supports_audio", audio ? "true" : "false"},
      {"visionAvailable", vision ? "true" : "false"},
      {"audioAvailable", audio ? "true" : "false"},
      {"multimodal", (vision || audio) ? "true" : "false"},
      {"backendTier", tier},
      {"probeRanVision", [](ProbeResult r) -> std::string {
           switch (r) {
             case ProbeResult::kPassed:  return "passed";
             case ProbeResult::kFailed:  return "failed";
             default:                    return "not_run";
           }
         }(engine_->modalitiesProbed().vision)},
      {"probeRanAudio",  [](ProbeResult r) -> std::string {
           switch (r) {
             case ProbeResult::kPassed:  return "passed";
             case ProbeResult::kFailed:  return "failed";
             default:                    return "not_run";
           }
         }(engine_->modalitiesProbed().audio)},
      {"accelerator", acceleratorName(config_.engineConfig.accelerator)},
      {"modelHasVision", caps.hasVision ? "true" : "false"},
      {"modelHasAudio", caps.hasAudio ? "true" : "false"},
      {"modelHasMtpDrafter", caps.hasMtpDrafter ? "true" : "false"},
      {"speculativeDecodingEnabled",
       (caps.hasMtpDrafter && config_.engineConfig.enableSpeculativeDecoding) ? "true" : "false"},
      {"contextWindowTokens",
       caps.contextWindowTokens > 0 ? std::to_string(caps.contextWindowTokens) : "unknown"},
      {"connector", "LiteRtLmChatCompletion"},
      {"thinkingTokenFormat", thinkingFmt},
      {"gpu_incompatible_environment",
       processGpuHealthState().isGpuPoisoned() ? "true" : "false"},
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

MultimodalValidationResult stripUnavailableModalities(
    const std::vector<com::cortexswarm::cortexkernel::core::ChatMessage>& history,
    bool vision_ok,
    bool audio_ok) {
  namespace core = com::cortexswarm::cortexkernel::core;

  MultimodalValidationResult result;
  result.history = history;

  int stripped_vision_turns = 0;
  int stripped_audio_turns = 0;

  for (auto& msg : result.history) {
    // WAV validation only for audio parts that will actually be processed.
    // Parts being stripped do not need format validation.
    if (audio_ok) {
      for (const auto& part : msg.parts) {
        if (auto err = LiteRtLmMultimodalMapping::validateWavFormat(part)) {
          core::InferenceResult err_result;
          err_result.finish_reason = core::FinishReason::OTHER;
          err_result.metadata["error"] = *err;
          ABSL_LOG(ERROR) << "[LiteRtLm] " << *err;
          result.error = std::move(err_result);
          return result;
        }
      }
    }

    if (vision_ok && audio_ok) continue;  // nothing to strip in this message

    std::vector<core::ContentPart> kept;
    bool had_image = false;
    bool had_audio = false;
    for (auto& part : msg.parts) {
      if (!vision_ok && part.type == core::ContentPartType::IMAGE) {
        had_image = true;
        continue;
      }
      if (!audio_ok && part.type == core::ContentPartType::AUDIO) {
        had_audio = true;
        continue;
      }
      kept.push_back(std::move(part));
    }
    if (had_image) ++stripped_vision_turns;
    if (had_audio) ++stripped_audio_turns;
    msg.parts = std::move(kept);
  }

  if (stripped_vision_turns > 0 || stripped_audio_turns > 0) {
    std::string modalities;
    if (stripped_vision_turns > 0) {
      result.meta["strippedVisionTurns"] = std::to_string(stripped_vision_turns);
      modalities = "vision";
    }
    if (stripped_audio_turns > 0) {
      result.meta["strippedAudioTurns"] = std::to_string(stripped_audio_turns);
      if (!modalities.empty()) modalities += ",";
      modalities += "audio";
    }
    result.meta["modalitiesStripped"] = modalities;
    // Explicit warning: callers sent media that the engine cannot process.
    // The engine is running text-only; image/audio content was silently removed.
    // Callers should check fetch_model_info().attributes["supports_vision/audio"]
    // before sending media, or inspect the "strippedVisionTurns"/"strippedAudioTurns"
    // metadata keys in the InferenceResult to detect degraded responses.
    ABSL_LOG(WARNING) << "[LiteRtLm] Stripped unavailable modalities (" << modalities
                      << "): " << stripped_vision_turns << " vision turn(s), "
                      << stripped_audio_turns << " audio turn(s) removed. "
                      << "Response is text-only. Check fetch_model_info() for "
                      << "supported modalities on this engine/platform.";
  }

  return result;
}

std::optional<com::cortexswarm::cortexkernel::core::InferenceResult>
LiteRtLmChatCompletion::applyBudgetPolicy(
    std::vector<com::cortexswarm::cortexkernel::core::ChatMessage>& history,
    std::unordered_map<std::string, std::string>& truncation_meta) const {
  namespace core = com::cortexswarm::cortexkernel::core;
  using Policy =
      com::cortexswarm::cortexkernel::ai::litertlm::LiteRtLmHistoryOverflowPolicy;

  const auto caps = engine_->modelCapabilities();
  const int budget = LiteRtLmTokenEstimator::effectiveBudget(
      config_.engineConfig.maxHistoryTokens, caps.contextWindowTokens);
  const int estimated = LiteRtLmTokenEstimator::estimatePrefill(history);

  if (estimated <= budget) return std::nullopt;

  switch (config_.engineConfig.historyOverflowPolicy) {
    case Policy::STOP: {
      int image_turns = 0;
      for (const auto& msg : history) {
        if (LiteRtLmHistoryTruncator::containsImage(msg)) image_turns++;
      }
      std::string hint = "KV cache budget exceeded. ";
      if (image_turns > 0) {
        hint += std::to_string(image_turns) + " image(s) at " +
                std::to_string(LiteRtLmTokenEstimator::kImageTokens) +
                " tokens each = " +
                std::to_string(image_turns * LiteRtLmTokenEstimator::kImageTokens) +
                " tokens. ";
      }
      hint += "Reduce history length or set historyOverflowPolicy=TRUNCATE_MIDDLE.";

      core::InferenceResult err;
      err.finish_reason = core::FinishReason::OTHER;
      err.metadata["error"] = "KV cache budget exceeded";
      err.metadata["estimatedTokens"] = std::to_string(estimated);
      err.metadata["budget"] = std::to_string(budget);
      err.metadata["compiledWindow"] =
          std::to_string(LiteRtLmTokenEstimator::kCompiledKvWindow);
      if (caps.contextWindowTokens > 0) {
        err.metadata["contextWindowTokens"] =
            std::to_string(caps.contextWindowTokens);
      }
      err.metadata["hint"] = std::move(hint);
      return err;
    }

    case Policy::TRUNCATE_MIDDLE: {
      auto result = LiteRtLmHistoryTruncator::truncateMiddle(history, budget);
      history = std::move(result.history);
      truncation_meta["truncated"] = "true";
      truncation_meta["droppedTurns"] = std::to_string(result.droppedTurns);
      truncation_meta["tokensAfter"] = std::to_string(result.estimatedTokens);
      truncation_meta["tokensBefore"] = std::to_string(estimated);
      return std::nullopt;
    }

    case Policy::ROLLING_WINDOW: {
      auto result = LiteRtLmHistoryTruncator::rollingWindow(history, budget);
      history = std::move(result.history);
      if (result.wasTruncated) {
        truncation_meta["truncated"] = "true";
        truncation_meta["droppedTurns"] = std::to_string(result.droppedTurns);
        truncation_meta["tokensAfter"] = std::to_string(result.estimatedTokens);
        truncation_meta["tokensBefore"] = std::to_string(estimated);
      }
      return std::nullopt;
    }
  }
  return std::nullopt;
}

#endif

}  // namespace cortexkernel::litertlm
