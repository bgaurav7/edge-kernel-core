#include "LiteRtLmModalityStripping.h"

#include <cortexkernel/core/ai/ErrorMessages.h>
#include <cortexkernel/core/ai/MetadataKeys.h>
#include <cortexkernel/core/ai/MetadataValues.h>

#include "LiteRtLmMultimodalMapping.h"

namespace cortexkernel::litertlm {

namespace ai = ::cortexkernel::core::ai;

ModalityStripResult stripUnavailableModalities(
    std::vector<ai::ChatMessage> history, bool vision_ok, bool audio_ok) {
  ModalityStripResult result;
  result.history = std::move(history);

  int stripped_vision_turns = 0;
  int stripped_audio_turns = 0;
  for (auto& msg : result.history) {
    if (audio_ok) {
      for (const auto& part : msg.parts) {
        if (auto err = LiteRtLmMultimodalMapping::validateWavFormat(part)) {
          ai::InferenceResult r;
          r.finish_reason = ai::FinishReason::OTHER;
          r.metadata[ai::MetadataKeys::ERROR] = *err;
          result.error = std::move(r);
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
    if (had_image) {
      ++stripped_vision_turns;
    }
    if (had_audio) {
      ++stripped_audio_turns;
    }
    msg.parts = std::move(kept);
  }

  if (stripped_vision_turns > 0) {
    result.meta[ai::MetadataKeys::STRIPPED_VISION_TURNS] =
        std::to_string(stripped_vision_turns);
  }
  if (stripped_audio_turns > 0) {
    result.meta[ai::MetadataKeys::STRIPPED_AUDIO_TURNS] =
        std::to_string(stripped_audio_turns);
  }
  const bool stripped_vision = stripped_vision_turns > 0;
  const bool stripped_audio = stripped_audio_turns > 0;
  if (stripped_vision || stripped_audio) {
    std::string modalities;
    if (stripped_vision) {
      modalities = ai::MetadataValues::MODALITY_VISION;
    }
    if (stripped_audio) {
      if (!modalities.empty()) {
        modalities += ",";
      }
      modalities += ai::MetadataValues::MODALITY_AUDIO;
    }
    result.meta[ai::MetadataKeys::MODALITIES_STRIPPED] = modalities;
  }

  return result;
}

}  // namespace cortexkernel::litertlm
