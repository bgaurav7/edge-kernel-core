#pragma once

#include <com/cortexswarm/cortexkernel/core/ContentPart.h>
#include <com/cortexswarm/cortexkernel/core/ContentPartType.h>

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
// array items. Purely functional — no engine, no I/O, no LiteRT-LM types.
class LiteRtLmMultimodalMapping {
 public:
  // IMAGE ContentPart → {"type":"image","path":"..."} or {"type":"image","blob":"..."}
  // Path takes priority over blob. Returns nullopt if part has neither.
  static std::optional<nlohmann::ordered_json> toImagePart(
      const com::cortexswarm::cortexkernel::core::ContentPart& part);

  // AUDIO ContentPart → {"type":"audio","path":"..."} or {"type":"audio","blob":"..."}
  // Path takes priority over blob. Returns nullopt if part has neither.
  static std::optional<nlohmann::ordered_json> toAudioPart(
      const com::cortexswarm::cortexkernel::core::ContentPart& part);

  static bool isMultimodal(
      const com::cortexswarm::cortexkernel::core::ContentPart& part);

  static bool containsImage(
      const std::vector<com::cortexswarm::cortexkernel::core::ContentPart>& parts);

  static bool containsAudio(
      const std::vector<com::cortexswarm::cortexkernel::core::ContentPart>& parts);

  static bool isTextOnly(
      const std::vector<com::cortexswarm::cortexkernel::core::ContentPart>& parts);
};

#endif  // CK_WITH_LITERTLM

}  // namespace cortexkernel::litertlm
