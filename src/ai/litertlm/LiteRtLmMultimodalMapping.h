#pragma once

#include <cortexkernel/core/ChatMessage.h>
#include <cortexkernel/core/ContentPart.h>
#include <cortexkernel/core/ContentPartType.h>

#ifdef CK_WITH_LITERTLM
#include <nlohmann/json.hpp>
#endif

#include <cstdint>
#include <optional>
#include <string>
#include <vector>

namespace cortexkernel::litertlm {

#ifdef CK_WITH_LITERTLM

// Converts IMAGE and AUDIO ContentParts to LiteRT-LM JsonMessage content
// array items. No engine or LiteRT-LM types used.
// validateWavFormat performs minimal file I/O (reads 12 bytes) for URL parts.
class LiteRtLmMultimodalMapping {
 public:
  // IMAGE ContentPart → {"type":"image","path":"..."} or {"type":"image","blob":"..."}
  // Path takes priority over blob. Returns nullopt if part has neither.
  static std::optional<nlohmann::ordered_json> toImagePart(
      const cortexkernel::core::ContentPart& part);

  // AUDIO ContentPart → {"type":"audio","path":"..."} or {"type":"audio","blob":"..."}
  // Path takes priority over blob. Returns nullopt if part has neither.
  static std::optional<nlohmann::ordered_json> toAudioPart(
      const cortexkernel::core::ContentPart& part);

  // Validates that an AUDIO ContentPart contains a complete WAV file
  // (RIFF/WAVE magic at bytes 0-3 and 8-11). Returns an error string if
  // invalid, nullopt if valid or if the part is not AUDIO.
  // For audioUrl parts, opens the file and reads the first 12 bytes.
  static std::optional<std::string> validateWavFormat(
      const cortexkernel::core::ContentPart& part);

  static bool isMultimodal(
      const cortexkernel::core::ContentPart& part);

  static bool containsImage(
      const std::vector<cortexkernel::core::ContentPart>& parts);

  static bool containsAudio(
      const std::vector<cortexkernel::core::ContentPart>& parts);

  static bool isTextOnly(
      const std::vector<cortexkernel::core::ContentPart>& parts);

  // Returns true if the last message in history has any TEXT, IMAGE, or AUDIO
  // parts remaining after validation/stripping.
  static bool finalTurnHasProcessableContent(
      const std::vector<cortexkernel::core::ChatMessage>& history);
};

#endif  // CK_WITH_LITERTLM

}  // namespace cortexkernel::litertlm
