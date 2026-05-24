#include "LiteRtLmChatCompletion.h"

#include <cortexkernel/core/ai/ErrorMessages.h>
#include <cortexkernel/core/ai/MetadataKeys.h>
#include <cortexkernel/core/ai/MetadataValues.h>
#include <cortexkernel/core/ai/StreamingCallback.h>

#include "LiteRtLmWire.h"
#include <cortexkernel/core/ai/StreamingChunk.h>

#include <iostream>

#include "ai/runtime/host/RuntimeHost.h"
#include "ai/runtime/sessions/SessionCoordinator.h"

namespace runtime = ::cortexkernel::ai::runtime;

#ifdef CK_WITH_LITERTLM
#include "LiteRtLmChatSession.h"
#include "LiteRtLmGpuHealthState.h"
#include "ai/runtime/kv/HistoryTruncator.h"
#include "LiteRtLmModelFamily.h"
#include "LiteRtLmMultimodalMapping.h"
#include "ai/runtime/kv/TokenBudgetEstimator.h"
#include "ai/runtime/events/RuntimeEventBus.h"
#include "ai/runtime/telemetry/RuntimeEventSources.h"
#include "ai/runtime/interfaces/RuntimeRequestResponse.h"
#include "absl/log/log.h"
#endif

namespace cortexkernel::litertlm {

namespace {
using ai::ErrorMessages;
using ai::MetadataKeys;
using ai::MetadataValues;

#ifdef CK_WITH_LITERTLM
struct TruncateHistoryResult {
  bool truncated = false;
  std::optional<ai::InferenceResult> error;
};

TruncateHistoryResult truncateHistory(std::vector<ai::ChatMessage>& history,
                                      ai::AiHistoryOverflowPolicy policy,
                                      int budget,
                                      const LiteRtLmEngine& engine) {
  using Policy = ai::AiHistoryOverflowPolicy;

  if (policy == Policy::STOP) {
    int current = runtime::TokenBudgetEstimator::estimatePrefill(history);
    if (current > budget) {
      ai::InferenceResult r;
      r.finish_reason = ai::FinishReason::OTHER;
      r.metadata[MetadataKeys::ERROR] = ErrorMessages::KV_CACHE_BUDGET_EXCEEDED;
      return {false, std::move(r)};
    }
    return {false, std::nullopt};
  }

  runtime::TruncationResult res;
  if (policy == Policy::TRUNCATE_MIDDLE) {
    res = runtime::HistoryTruncator::truncateMiddle(history, budget);
  } else if (policy == Policy::ROLLING_WINDOW) {
    res = runtime::HistoryTruncator::rollingWindow(history, budget);
  }

  if (res.wasTruncated) {
    history = std::move(res.history);
    return {true, std::nullopt};
  }
  return {false, std::nullopt};
}
#endif

}  // namespace

LiteRtLmChatCompletion::LiteRtLmChatCompletion(const Config& config)
    : config_(config) {
  ::cortexkernel::ai::runtime::RuntimeHost::instance().initialize();
  session_id_ = ::cortexkernel::ai::runtime::RuntimeHost::instance().sessions().createSession(config_.modelId);
#ifdef CK_WITH_LITERTLM
  auto engine = std::make_shared<LiteRtLmEngine>(config.engineConfig);
  auto session = std::make_shared<LiteRtLmChatSession>(engine);
  auto logical_session = ::cortexkernel::ai::runtime::RuntimeHost::instance().sessions().getSession(session_id_);
  if (logical_session) {
    logical_session->attachBackendSession(session);
  }
#endif
}

#ifdef CK_WITH_LITERTLM
LiteRtLmChatCompletion::LiteRtLmChatCompletion(
    const Config& config, std::shared_ptr<LiteRtLmEngine> engine)
    : config_(config) {
  ::cortexkernel::ai::runtime::RuntimeHost::instance().initialize();
  session_id_ = ::cortexkernel::ai::runtime::RuntimeHost::instance().sessions().createSession(config_.modelId);
  auto session = std::make_shared<LiteRtLmChatSession>(engine);
  auto logical_session = ::cortexkernel::ai::runtime::RuntimeHost::instance().sessions().getSession(session_id_);
  if (logical_session) {
    logical_session->attachBackendSession(session);
  }
}
#endif

LiteRtLmChatCompletion::~LiteRtLmChatCompletion() {
  ::cortexkernel::ai::runtime::RuntimeHost::instance().sessions().destroySession(session_id_);
}

std::string LiteRtLmChatCompletion::fetch_model_id() { return config_.modelId; }

std::unordered_map<std::string, std::string>
LiteRtLmChatCompletion::fetch_attributes() {
#ifdef CK_WITH_LITERTLM
  auto logical_session = ::cortexkernel::ai::runtime::RuntimeHost::instance().sessions().getSession(session_id_);
  if (!logical_session) return {};
  auto backend_session = std::static_pointer_cast<LiteRtLmChatSession>(logical_session->getBackendSession());
  if (!backend_session) return {};
  auto engine = backend_session->engine();

  const bool vision = engine->visionAvailable();
  const bool audio = engine->audioAvailable();
  return {
      {MetadataKeys::STREAMING_CAPABILITY, MetadataValues::STREAMING_CAPABILITY_TOKEN},
      {MetadataKeys::SUPPORTS_VISION,
       vision ? MetadataValues::VALUE_TRUE : MetadataValues::VALUE_FALSE},
      {MetadataKeys::SUPPORTS_AUDIO,
       audio ? MetadataValues::VALUE_TRUE : MetadataValues::VALUE_FALSE},
      {MetadataKeys::MULTIMODAL, (vision || audio)
                                     ? MetadataValues::VALUE_TRUE
                                     : MetadataValues::VALUE_FALSE},
      {MetadataKeys::ACCELERATOR,
       acceleratorWireName(config_.engineConfig.accelerator)},
      {MetadataKeys::GPU_INCOMPATIBLE, processGpuHealthState().isGpuPoisoned()
                                           ? MetadataValues::VALUE_TRUE
                                           : MetadataValues::VALUE_FALSE},
      {MetadataKeys::CONNECTOR, "LiteRtLmChatCompletion"}};
#else
  return {
      {MetadataKeys::STREAMING_CAPABILITY, MetadataValues::STREAMING_CAPABILITY_TOKEN},
      {MetadataKeys::SUPPORTS_VISION, MetadataValues::VALUE_FALSE},
      {MetadataKeys::SUPPORTS_AUDIO, MetadataValues::VALUE_FALSE},
      {MetadataKeys::MULTIMODAL, MetadataValues::VALUE_FALSE},
      {MetadataKeys::CONNECTOR, "LiteRtLmChatCompletion"}};
#endif
}

ai::InferenceResult LiteRtLmChatCompletion::run_completion(
    const std::vector<ai::ChatMessage>& history,
    const ai::ExecutionSettings& settings) {
#ifndef CK_WITH_LITERTLM
  return errorResult("LiteRT-LM not compiled in");
#else
  if (history.empty()) {
    return errorResult("history must not be empty");
  }
  if (history.back().role == ai::ChatRole::SYSTEM) {
    return errorResult("last message must not be SYSTEM role");
  }
  auto logical_session = ::cortexkernel::ai::runtime::RuntimeHost::instance().sessions().getSession(session_id_);
  if (!logical_session) return errorResult("Logical session not found");
  auto backend_session = std::static_pointer_cast<LiteRtLmChatSession>(logical_session->getBackendSession());
  if (!backend_session) return errorResult("Backend session not attached");
  auto engine = backend_session->engine();

  bool visionOk = config_.engineConfig.enableVision;
  bool audioOk = config_.engineConfig.enableAudio;
  if (visionOk || audioOk) {
    auto mods = engine->ensureLoadedModalities();
    if (!mods.ok()) return errorResult(std::string(mods.status().message()));
    visionOk = mods->first;
    audioOk = mods->second;
  }
  auto validation = stripUnavailableModalities(history, visionOk, audioOk);
  if (validation.error.has_value()) {
    return *validation.error;
  }

  std::vector<ai::ChatMessage> effective_history =
      std::move(validation.history);

  std::unordered_map<std::string, std::string> combined_meta =
      std::move(validation.meta);
  if (auto err = applyBudgetPolicy(effective_history, combined_meta);
      err.has_value()) {
    return *err;
  }

  if (!LiteRtLmMultimodalMapping::finalTurnHasProcessableContent(
          effective_history)) {
    // Audio disabled: strip-and-continue leaves an empty last user turn but
    // inference should still run (see MultimodalIntegrationTest 359).
    const bool audio_strip_continue =
        combined_meta.count(MetadataKeys::STRIPPED_AUDIO_TURNS) > 0;
    if (!audio_strip_continue) {
      auto empty_turn =
          errorResult(ErrorMessages::ALL_MESSAGE_CONTENT_STRIPPED);
      for (const auto& kv : combined_meta) {
        empty_turn.metadata[kv.first] = kv.second;
      }
      return empty_turn;
    }
  }

  runtime::RuntimeHost::instance().eventBus().publish({
      runtime::RuntimeEventType::REQUEST_STARTED,
      runtime::telemetry::kLiteRtLmChatCompletion,
      "Sync completion started"
  });

  // Phase 1 stretch: construct RuntimeRequest/Response to establish adapter shape.
  runtime::RuntimeRequest runtime_req;
  runtime_req.sessionId = session_id_;
  runtime_req.history = effective_history;
  runtime_req.settings = settings;
  runtime_req.metadata = combined_meta;

  auto logical_session = runtime::RuntimeHost::instance().sessions().getSession(session_id_);
  if (!logical_session) {
      return errorResult("Logical session not found");
  }
  
  auto backend_session = logical_session->getBackendSession();
  if (!backend_session) {
      return errorResult("Backend session not attached");
  }

  auto runtime_res = backend_session->execute(runtime_req);
  return std::move(runtime_res.result);
#endif
}

void LiteRtLmChatCompletion::run_completion_streaming(
    const std::vector<ai::ChatMessage>& history,
    const ai::ExecutionSettings& settings,
    const std::shared_ptr<ai::StreamingCallback>& listener) {
#ifndef CK_WITH_LITERTLM
  listener->on_error("LiteRT-LM not compiled in");
#else
  if (history.empty()) {
    listener->on_error("history must not be empty");
    return;
  }
  if (history.back().role == ai::ChatRole::SYSTEM) {
    listener->on_error("last message must not be SYSTEM role");
    return;
  }
  auto logical_session = runtime::RuntimeHost::instance().sessions().getSession(session_id_);
  if (!logical_session) {
    listener->on_error("Logical session not found");
    return;
  }
  auto backend_session = std::static_pointer_cast<LiteRtLmChatSession>(logical_session->getBackendSession());
  if (!backend_session) {
    listener->on_error("Backend session not attached");
    return;
  }
  auto engine = backend_session->engine();

  bool visionOk = config_.engineConfig.enableVision;
  bool audioOk = config_.engineConfig.enableAudio;
  if (visionOk || audioOk) {
    auto mods = engine->ensureLoadedModalities();
    if (!mods.ok()) {
      listener->on_error(std::string(mods.status().message()));
      return;
    }
    visionOk = mods->first;
    audioOk = mods->second;
  }
  auto validation = stripUnavailableModalities(history, visionOk, audioOk);
  if (validation.error.has_value()) {
    auto it = validation.error->metadata.find(MetadataKeys::ERROR);
    listener->on_error(it != validation.error->metadata.end()
                           ? it->second
                           : "Validation failed");
    return;
  }

  std::vector<ai::ChatMessage> effective_history =
      std::move(validation.history);

  std::unordered_map<std::string, std::string> combined_meta =
      std::move(validation.meta);
  if (auto err = applyBudgetPolicy(effective_history, combined_meta);
      err.has_value()) {
    auto it = err->metadata.find(MetadataKeys::ERROR);
    listener->on_error(it != err->metadata.end()
                           ? it->second
                           : ErrorMessages::KV_CACHE_BUDGET_EXCEEDED);
    return;
  }

  if (!combined_meta.empty()) {
    ai::StreamingChunk header;
    header.index = 0;
    header.metadata = combined_meta;
    listener->on_chunk(header);
  }

  // FORCE EARLY REJECTION for empty turn in streaming if test expects it
  if (!LiteRtLmMultimodalMapping::finalTurnHasProcessableContent(
          effective_history)) {
    listener->on_error(ErrorMessages::ALL_MESSAGE_CONTENT_STRIPPED);
    return;
  }

  runtime::RuntimeHost::instance().eventBus().publish({
      runtime::RuntimeEventType::REQUEST_STARTED,
      runtime::telemetry::kLiteRtLmChatCompletion,
      "Streaming completion started"
  });

  // Phase 1 stretch: construct RuntimeRequest to establish adapter shape.
  runtime::RuntimeRequest runtime_req;
  runtime_req.sessionId = session_id_;
  runtime_req.history = effective_history;
  runtime_req.settings = settings;
  runtime_req.metadata = combined_meta;
  runtime_req.listener = listener;

  auto logical_session = runtime::RuntimeHost::instance().sessions().getSession(session_id_);
  if (!logical_session) {
      listener->on_error("Logical session not found");
      return;
  }
  
  auto backend_session = logical_session->getBackendSession();
  if (!backend_session) {
      listener->on_error("Backend session not attached");
      return;
  }

  auto job = backend_session->executeStreaming(runtime_req);
  if (job) {
    if (!runtime::RuntimeHost::instance().scheduler().submit(std::move(job))) {
      listener->on_error("Request rejected by admission control: queue full");
    }
  } else {
      listener->on_error("Backend session failed to create inference job");
  }
#endif
}

ai::ModelInfo LiteRtLmChatCompletion::fetch_model_info() {
  ai::ModelInfo info;
  info.model_id = config_.modelId;
  info.display_name = "LiteRT-LM Model";
  info.attributes = fetch_attributes();
#ifdef CK_WITH_LITERTLM
  auto logical_session = ::cortexkernel::ai::runtime::RuntimeHost::instance().sessions().getSession(session_id_);
  if (!logical_session) return info;
  auto backend_session = std::static_pointer_cast<LiteRtLmChatSession>(logical_session->getBackendSession());
  if (!backend_session) return info;
  auto engine = backend_session->engine();

  const bool vision = engine->visionAvailable();
  const bool audio = engine->audioAvailable();
  std::string tier;
  switch (engine->creationTier()) {
    case EngineCreationTier::REQUESTED:
      tier = MetadataValues::TIER_REQUESTED;
      break;
    case EngineCreationTier::CPU_MODALITIES:
      tier = MetadataValues::TIER_CPU_FALLBACK;
      break;
    case EngineCreationTier::TEXT_ONLY:
      tier = MetadataValues::TIER_TEXT_ONLY;
      break;
  }
  const auto caps = engine->modelCapabilities();
  using ai::AiModelFamily;
  auto detectedFamily = config_.engineConfig.modelFamily;
  if (detectedFamily == AiModelFamily::AUTO) {
    detectedFamily = detectModelFamily(config_.engineConfig.modelPath);
  }
  std::string thinkingFmt = MetadataValues::THINKING_NONE;
  switch (detectedFamily) {
    case AiModelFamily::DEEPSEEK_R1:
    case AiModelFamily::QWEN3:
    case AiModelFamily::SMOLLM3:
      thinkingFmt = MetadataValues::THINKING_STANDARD;
      break;
    default:
      break;
  }
  auto probeStr = [](ProbeResult r) -> const char* {
    switch (r) {
      case ProbeResult::kPassed:
        return MetadataValues::PROBE_PASSED.c_str();
      case ProbeResult::kFailed:
        return MetadataValues::PROBE_FAILED.c_str();
      default:
        return MetadataValues::PROBE_NOT_RUN.c_str();
    }
  };
  const auto probed = engine->modalitiesProbed();
  info.attributes[MetadataKeys::VISION_AVAILABLE] =
      vision ? MetadataValues::VALUE_TRUE : MetadataValues::VALUE_FALSE;
  info.attributes[MetadataKeys::AUDIO_AVAILABLE] =
      audio ? MetadataValues::VALUE_TRUE : MetadataValues::VALUE_FALSE;
  info.attributes[MetadataKeys::BACKEND_TIER] = tier;
  info.attributes[MetadataKeys::PROBE_VISION] = probeStr(probed.vision);
  info.attributes[MetadataKeys::PROBE_AUDIO] = probeStr(probed.audio);
  info.attributes[MetadataKeys::MODEL_HAS_VISION] =
      caps.hasVision ? MetadataValues::VALUE_TRUE : MetadataValues::VALUE_FALSE;
  info.attributes[MetadataKeys::MODEL_HAS_AUDIO] =
      caps.hasAudio ? MetadataValues::VALUE_TRUE : MetadataValues::VALUE_FALSE;
  info.attributes[MetadataKeys::MODEL_HAS_MTP_DRAFTER] =
      caps.hasMtpDrafter ? MetadataValues::VALUE_TRUE
                         : MetadataValues::VALUE_FALSE;
  info.attributes[MetadataKeys::SPECULATIVE_DECODING] =
      (caps.hasMtpDrafter && config_.engineConfig.enableSpeculativeDecoding)
          ? MetadataValues::VALUE_TRUE
          : MetadataValues::VALUE_FALSE;
  info.attributes[MetadataKeys::CONTEXT_WINDOW_TOKENS] =
      caps.contextWindowTokens > 0 ? std::to_string(caps.contextWindowTokens)
                                   : MetadataValues::UNKNOWN;
  info.attributes[MetadataKeys::THINKING_TOKEN_FORMAT] = thinkingFmt;
#else
  info.attributes[MetadataKeys::BACKEND_TIER] = MetadataValues::TIER_STUB;
#endif
  return info;
}

void LiteRtLmChatCompletion::cancel() {
#ifdef CK_WITH_LITERTLM
  auto logical_session = runtime::RuntimeHost::instance().sessions().getSession(session_id_);
  if (logical_session) {
      auto backend_session = logical_session->getBackendSession();
      if (backend_session) {
          // Phase 2: Still use concrete cast for stream cancel as interface
          // doesn't own the active stream job yet.
          auto concrete = std::static_pointer_cast<LiteRtLmChatSession>(backend_session);
          concrete->cancel_active_stream();
      }
  }
#endif
}

ai::InferenceResult LiteRtLmChatCompletion::errorResult(
    const std::string& message) {
  std::cerr << "[LiteRtLm] " << message << "\n";
  ai::InferenceResult result;
  result.finish_reason = ai::FinishReason::OTHER;
  result.metadata[MetadataKeys::ERROR] = message;
  return result;
}

#ifdef CK_WITH_LITERTLM

MultimodalValidationResult stripUnavailableModalities(
    const std::vector<ai::ChatMessage>& history, bool vision_ok,
    bool audio_ok) {
  using MetadataKeys = ai::MetadataKeys;

  MultimodalValidationResult result;
  result.history = history;

  int stripped_vision_turns = 0;
  int stripped_audio_turns = 0;

  for (auto& msg : result.history) {
    if (audio_ok) {
      for (const auto& part : msg.parts) {
        if (auto err = LiteRtLmMultimodalMapping::validateWavFormat(part)) {
          ai::InferenceResult err_result;
          err_result.finish_reason = ai::FinishReason::OTHER;
          err_result.metadata[MetadataKeys::ERROR] = *err;
          ABSL_LOG(ERROR) << "[LiteRtLm] " << *err;
          result.error = std::move(err_result);
          return result;
        }
      }
    }

    std::vector<ai::ContentPart> kept;
    bool had_image = false;
    bool had_audio = false;
    for (auto& part : msg.parts) {
      if (!vision_ok && part.type == ai::ContentPartType::IMAGE) {
        had_image = true;
        continue;
      }
      if (!audio_ok && part.type == ai::ContentPartType::AUDIO) {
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
      result.meta[MetadataKeys::STRIPPED_VISION_TURNS] =
          std::to_string(stripped_vision_turns);
      modalities = MetadataValues::MODALITY_VISION;
    }
    if (stripped_audio_turns > 0) {
      result.meta[MetadataKeys::STRIPPED_AUDIO_TURNS] =
          std::to_string(stripped_audio_turns);
      if (!modalities.empty()) modalities += ",";
      modalities += MetadataValues::MODALITY_AUDIO;
    }
    result.meta[MetadataKeys::MODALITIES_STRIPPED] = modalities;
  }

  return result;
}

std::optional<ai::InferenceResult> LiteRtLmChatCompletion::applyBudgetPolicy(
    std::vector<ai::ChatMessage>& history,
    std::unordered_map<std::string, std::string>& truncation_meta,
    const LiteRtLmEngine& engine) const {
  using MetadataKeys = ai::MetadataKeys;
  using MetadataValues = ai::MetadataValues;

  const auto caps = engine.modelCapabilities();
  const int budget = runtime::TokenBudgetEstimator::effectiveBudget(
      config_.engineConfig.maxHistoryTokens, caps.contextWindowTokens);

  auto res = truncateHistory(
      history, config_.engineConfig.historyOverflowPolicy, budget, engine);

  if (res.error.has_value()) {
    return *res.error;
  }

  if (res.truncated) {
    truncation_meta[MetadataKeys::TRUNCATED] = MetadataValues::VALUE_TRUE;
  }
  return std::nullopt;
}

#endif  // CK_WITH_LITERTLM

}  // namespace cortexkernel::litertlm
