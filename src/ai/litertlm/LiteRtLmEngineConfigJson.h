#pragma once

#include <exception>
#include <iostream>
#include <nlohmann/json.hpp>
#include <string>

#include "LiteRtLmEngineConfig.h"

namespace edgekernel::litertlm {

using json = nlohmann::json;

inline std::string serializeEngineConfig(const EngineConfig& cfg) {
  json j;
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

inline EngineConfig deserializeEngineConfig(const std::string& json_str) {
  EngineConfig cfg;
  if (json_str.empty()) return cfg;
  try {
    auto j = json::parse(json_str);
    if (j.contains("modelPath")) cfg.modelPath = j["modelPath"];
    if (j.contains("accelerator"))
      cfg.accelerator = static_cast<ai::AiAccelerator>(j["accelerator"]);
    if (j.contains("allowFallback")) cfg.allowFallback = j["allowFallback"];
    if (j.contains("enableVision")) cfg.enableVision = j["enableVision"];
    if (j.contains("enableAudio")) cfg.enableAudio = j["enableAudio"];
    if (j.contains("visionAccelerator"))
      cfg.visionAccelerator =
          static_cast<ai::AiAccelerator>(j["visionAccelerator"]);
    if (j.contains("audioAccelerator"))
      cfg.audioAccelerator =
          static_cast<ai::AiAccelerator>(j["audioAccelerator"]);
    if (j.contains("waitTimeoutSeconds"))
      cfg.waitTimeoutSeconds = j["waitTimeoutSeconds"];
    if (j.contains("allowModalityFallback"))
      cfg.allowModalityFallback = j["allowModalityFallback"];
    if (j.contains("probeMultimodalOnInit"))
      cfg.probeMultimodalOnInit = j["probeMultimodalOnInit"];
    if (j.contains("historyOverflowPolicy"))
      cfg.historyOverflowPolicy =
          static_cast<ai::AiHistoryOverflowPolicy>(j["historyOverflowPolicy"]);
    if (j.contains("maxHistoryTokens"))
      cfg.maxHistoryTokens = j["maxHistoryTokens"];
    if (j.contains("enableSpeculativeDecoding"))
      cfg.enableSpeculativeDecoding = j["enableSpeculativeDecoding"];
    if (j.contains("modelFamily"))
      cfg.modelFamily = static_cast<ai::AiModelFamily>(j["modelFamily"]);
  } catch (const std::exception& e) {
    std::cerr << "[LiteRtLm] bad config json, keeping defaults: " << e.what()
              << "\n";
  }
  return cfg;
}

inline std::string serializeEmbeddingConfig(const EmbeddingSessionConfig& cfg) {
  json j;
  j["modelPath"] = cfg.modelPath;
  j["accelerator"] = static_cast<int>(cfg.accelerator);
  j["allowFallback"] = cfg.allowFallback;
  j["embeddingDimension"] = cfg.embeddingDimension;
  return j.dump();
}

inline EmbeddingSessionConfig deserializeEmbeddingConfig(
    const std::string& json_str) {
  EmbeddingSessionConfig cfg{"", 0, ai::AiAccelerator::AUTO, true};
  if (json_str.empty()) return cfg;
  try {
    auto j = json::parse(json_str);
    if (j.contains("modelPath")) cfg.modelPath = j["modelPath"];
    if (j.contains("accelerator"))
      cfg.accelerator = static_cast<ai::AiAccelerator>(j["accelerator"]);
    if (j.contains("allowFallback")) cfg.allowFallback = j["allowFallback"];
    if (j.contains("embeddingDimension"))
      cfg.embeddingDimension = j["embeddingDimension"];
  } catch (const std::exception& e) {
    std::cerr << "[LiteRtLm] bad config json, keeping defaults: " << e.what()
              << "\n";
  }
  return cfg;
}

}  // namespace edgekernel::litertlm
