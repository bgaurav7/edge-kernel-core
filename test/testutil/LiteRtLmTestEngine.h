#pragma once

#ifdef LITEKERNEL_WITH_LITERTLM

#include "LiteRtLmBackendAdapter.h"
#include "LiteRtLmChatSession.h"
#include "LiteRtLmEngine.h"
#include "LiteRtLmEngineConfig.h"
#include "ai/runtime/interfaces/RuntimeRequestResponse.h"

#include <nlohmann/json.hpp>

#include <memory>
#include <string>

namespace litekernel::litertlm::testutil {

namespace runtime = ::litekernel::ai::runtime;

inline std::string serializeEngineConfigJson(const EngineConfig& cfg) {
  nlohmann::json j;
  j["modelPath"] = cfg.modelPath;
  j["accelerator"] = static_cast<int>(cfg.accelerator);
  j["allowFallback"] = cfg.allowFallback;
  j["enableVision"] = cfg.enableVision;
  j["enableAudio"] = cfg.enableAudio;
  j["visionAccelerator"] = static_cast<int>(cfg.visionAccelerator);
  j["audioAccelerator"] = static_cast<int>(cfg.audioAccelerator);
  j["waitTimeoutSeconds"] = cfg.waitTimeoutSeconds;
  j["allowModalityFallback"] = cfg.allowModalityFallback;
  j["probeMultimodalOnInit"] = cfg.probeMultimodalOnInit;
  j["historyOverflowPolicy"] = static_cast<int>(cfg.historyOverflowPolicy);
  j["maxHistoryTokens"] = cfg.maxHistoryTokens;
  j["enableSpeculativeDecoding"] = cfg.enableSpeculativeDecoding;
  j["modelFamily"] = static_cast<int>(cfg.modelFamily);
  return j.dump();
}

inline std::shared_ptr<LiteRtLmEngine> loadTestEngine(const EngineConfig& cfg) {
  LiteRtLmBackendAdapter adapter;
  runtime::RuntimeRequest req;
  req.backend_config_json = serializeEngineConfigJson(cfg);
  auto session = adapter.createSession(cfg.modelPath, req);
  if (!session) {
    return nullptr;
  }
  auto chat_session = std::dynamic_pointer_cast<LiteRtLmChatSession>(session);
  if (!chat_session) {
    return nullptr;
  }
  return chat_session->engine();
}

}  // namespace litekernel::litertlm::testutil

#endif  // LITEKERNEL_WITH_LITERTLM
