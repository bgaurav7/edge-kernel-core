#pragma once

#include <edgekernel/core/ai/ChatMessage.h>
#include <edgekernel/core/ai/ContentPart.h>

#ifdef EDGEKERNEL_WITH_LITERTLM
#include <nlohmann/json.hpp>
#endif

#include <optional>
#include <string>
#include <vector>

namespace edgekernel::litertlm {

namespace ai = ::edgekernel::core::ai;
#ifdef EDGEKERNEL_WITH_LITERTLM

// IMAGE/AUDIO ContentPart → LiteRT-LM content array items (type + blob/path).
class LiteRtLmMultimodalMapping {
 public:
  // {"type":"image","blob":"<base64>"} per LiteRT-LM data_utils.h
  // Returns nullopt unless type is IMAGE and both data and mime_type are set.
  static std::optional<nlohmann::ordered_json> toImagePart(
      const ai::ContentPart& part);

  // {"type":"audio","blob":"<base64>"} per LiteRT-LM data_utils.h
  // Returns nullopt unless type is AUDIO and both data and mime_type are set.
  static std::optional<nlohmann::ordered_json> toAudioPart(
      const ai::ContentPart& part);

  // Validates base64 WAV payload (RIFF at 0–3, WAVE at 8–11). Returns an error
  // string if invalid; nullopt if valid or if the part is not AUDIO.
  static std::optional<std::string> validateWavFormat(
      const ai::ContentPart& part);

  static bool isMultimodal(const ai::ContentPart& part);

  static bool containsImage(const std::vector<ai::ContentPart>& parts);

  static bool containsAudio(const std::vector<ai::ContentPart>& parts);

  static bool isTextOnly(const std::vector<ai::ContentPart>& parts);

  // True when the last message can be sent to the model: non-empty TEXT or
  // encodable IMAGE/AUDIO, TOOL results, or assistant tool-call metadata.
  static bool finalTurnHasProcessableContent(
      const std::vector<ai::ChatMessage>& history);
};

#endif  // EDGEKERNEL_WITH_LITERTLM

}  // namespace edgekernel::litertlm
