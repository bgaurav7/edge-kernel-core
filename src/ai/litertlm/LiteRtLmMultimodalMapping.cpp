#include "LiteRtLmMultimodalMapping.h"

#ifdef LITEKERNEL_WITH_LITERTLM

#include <ai/Base64.h>
#include <litekernel/core/ai/JsonKeys.h>
#include <litekernel/core/ai/MetadataKeys.h>

#include <algorithm>
#include <cstring>

namespace litekernel::litertlm {

namespace ai = ::litekernel::core::ai;
namespace {

using ai::ContentPart;
using ai::ContentPartType;

bool hasEncodedPayload(const ContentPart& part) {
  return part.data.has_value() && part.mime_type.has_value() &&
         !part.data->empty() && !part.mime_type->empty();
}

bool isRiffWave(const std::vector<uint8_t>& bytes) {
  if (bytes.size() < 12) {
    return false;
  }
  return std::memcmp(bytes.data(), "RIFF", 4) == 0 &&
         std::memcmp(bytes.data() + 8, "WAVE", 4) == 0;
}

}  // namespace

std::optional<nlohmann::ordered_json> LiteRtLmMultimodalMapping::toImagePart(
    const ai::ContentPart& part) {
  if (part.type != ContentPartType::IMAGE || !hasEncodedPayload(part)) {
    return std::nullopt;
  }
  nlohmann::ordered_json j;
  j[ai::JsonKeys::TYPE] = ai::JsonKeys::TYPE_VALUE_IMAGE;
  j[ai::JsonKeys::BLOB] = *part.data;
  return j;
}

std::optional<nlohmann::ordered_json> LiteRtLmMultimodalMapping::toAudioPart(
    const ai::ContentPart& part) {
  if (part.type != ContentPartType::AUDIO || !hasEncodedPayload(part)) {
    return std::nullopt;
  }
  nlohmann::ordered_json j;
  j[ai::JsonKeys::TYPE] = ai::JsonKeys::TYPE_VALUE_AUDIO;
  j[ai::JsonKeys::BLOB] = *part.data;
  return j;
}

std::optional<std::string> LiteRtLmMultimodalMapping::validateWavFormat(
    const ai::ContentPart& part) {
  if (part.type != ContentPartType::AUDIO) {
    return std::nullopt;
  }
  if (!part.data.has_value() || part.data->empty()) {
    return std::string("AUDIO ContentPart requires non-empty base64 data");
  }

  const std::vector<uint8_t> bytes = ai::base64Decode(*part.data);
  if (bytes.empty()) {
    return std::string("AUDIO ContentPart data is not valid base64");
  }
  if (!isRiffWave(bytes)) {
    return std::string(
        "AUDIO ContentPart must be a complete WAV file (RIFF/WAVE header)");
  }
  return std::nullopt;
}

bool LiteRtLmMultimodalMapping::isMultimodal(const ai::ContentPart& part) {
  return part.type == ContentPartType::IMAGE ||
         part.type == ContentPartType::AUDIO;
}

bool LiteRtLmMultimodalMapping::containsImage(
    const std::vector<ContentPart>& parts) {
  return std::any_of(parts.begin(), parts.end(), [](const ContentPart& p) {
    return p.type == ContentPartType::IMAGE;
  });
}

bool LiteRtLmMultimodalMapping::containsAudio(
    const std::vector<ContentPart>& parts) {
  return std::any_of(parts.begin(), parts.end(), [](const ContentPart& p) {
    return p.type == ContentPartType::AUDIO;
  });
}

bool LiteRtLmMultimodalMapping::isTextOnly(
    const std::vector<ContentPart>& parts) {
  return !containsImage(parts) && !containsAudio(parts);
}

bool LiteRtLmMultimodalMapping::finalTurnHasProcessableContent(
    const std::vector<ai::ChatMessage>& history) {
  if (history.empty()) {
    return false;
  }
  const auto& msg = history.back();

  if (msg.role == ai::ChatRole::TOOL && !msg.tool_results.empty()) {
    return true;
  }

  if (msg.role == ai::ChatRole::ASSISTANT) {
    if (msg.metadata.count(ai::MetadataKeys::LITERT_WIRE_MESSAGE) > 0) {
      return true;
    }
  }

  for (const auto& part : msg.parts) {
    switch (part.type) {
      case ai::ContentPartType::TEXT:
        if (part.text.has_value() && !part.text->empty()) {
          return true;
        }
        break;
      case ai::ContentPartType::IMAGE:
      case ai::ContentPartType::AUDIO:
        if (hasEncodedPayload(part)) {
          return true;
        }
        break;
      default:
        break;
    }
  }
  return false;
}

}  // namespace litekernel::litertlm

#endif  // LITEKERNEL_WITH_LITERTLM
