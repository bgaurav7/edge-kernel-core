#pragma once

#include <cstdint>
#include <exception>
#include <iostream>
#include <nlohmann/json.hpp>
#include <optional>
#include <stdexcept>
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

// Reads an integer-valued enum field. Accepts only a JSON integer inside
// [first, last] (the enumerators are consecutive from zero); anything else is
// an error, so a bad config is rejected instead of cast into an invalid enum.
template <typename E>
inline bool readEnum(const json& j, const char* key, E first, E last, E& out) {
  if (!j.contains(key)) return true;
  const json& v = j[key];
  if (!v.is_number_integer()) return false;
  const auto n = v.get<std::int64_t>();
  if (n < static_cast<std::int64_t>(first) ||
      n > static_cast<std::int64_t>(last)) {
    return false;
  }
  out = static_cast<E>(n);
  return true;
}

// An empty string gives the defaults. Malformed JSON, a wrong field type or an
// out-of-range enum gives std::nullopt, and the caller must not start an engine
// from a config it could not read.
inline std::optional<EngineConfig> deserializeEngineConfig(
    const std::string& json_str) {
  EngineConfig cfg;
  if (json_str.empty()) return cfg;
  try {
    const auto j = json::parse(json_str);
    if (!j.is_object()) throw std::invalid_argument("config is not an object");
    if (j.contains("modelPath")) cfg.modelPath = j["modelPath"];
    if (j.contains("allowFallback")) cfg.allowFallback = j["allowFallback"];
    if (j.contains("enableVision")) cfg.enableVision = j["enableVision"];
    if (j.contains("enableAudio")) cfg.enableAudio = j["enableAudio"];
    if (j.contains("waitTimeoutSeconds"))
      cfg.waitTimeoutSeconds = j["waitTimeoutSeconds"];
    if (j.contains("allowModalityFallback"))
      cfg.allowModalityFallback = j["allowModalityFallback"];
    if (j.contains("probeMultimodalOnInit"))
      cfg.probeMultimodalOnInit = j["probeMultimodalOnInit"];
    if (j.contains("maxHistoryTokens"))
      cfg.maxHistoryTokens = j["maxHistoryTokens"];
    if (j.contains("enableSpeculativeDecoding"))
      cfg.enableSpeculativeDecoding = j["enableSpeculativeDecoding"];
    using A = ai::AiAccelerator;
    const bool ok =
        readEnum(j, "accelerator", A::CPU, A::AUTO, cfg.accelerator) &&
        readEnum(j, "visionAccelerator", A::CPU, A::AUTO,
                 cfg.visionAccelerator) &&
        readEnum(j, "audioAccelerator", A::CPU, A::AUTO,
                 cfg.audioAccelerator) &&
        readEnum(j, "historyOverflowPolicy", ai::AiHistoryOverflowPolicy::STOP,
                 ai::AiHistoryOverflowPolicy::ROLLING_WINDOW,
                 cfg.historyOverflowPolicy) &&
        readEnum(j, "modelFamily", ai::AiModelFamily::AUTO,
                 ai::AiModelFamily::GENERIC, cfg.modelFamily);
    if (!ok) throw std::out_of_range("enum field missing or out of range");
  } catch (const std::exception& e) {
    std::cerr << "[LiteRtLm] rejecting engine config: " << e.what() << "\n";
    return std::nullopt;
  }
  return cfg;
}

}  // namespace edgekernel::litertlm
