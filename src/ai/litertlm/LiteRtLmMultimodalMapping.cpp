#include "LiteRtLmMultimodalMapping.h"

#ifdef CK_WITH_LITERTLM

#include "LiteRtLmUtils.h"

#include <algorithm>
#include <iostream>

namespace cortexkernel::litertlm {

namespace {

using com::cortexswarm::cortexkernel::core::ContentPart;
using com::cortexswarm::cortexkernel::core::ContentPartType;

nlohmann::ordered_json bytesToBlobJson(
    const std::vector<int8_t>& raw, const std::string& type) {
  std::vector<uint8_t> bytes;
  bytes.reserve(raw.size());
  for (int8_t b : raw) bytes.push_back(static_cast<uint8_t>(b));
  return nlohmann::ordered_json{{"type", type}, {"blob", base64Encode(bytes)}};
}

}  // namespace

std::optional<nlohmann::ordered_json> LiteRtLmMultimodalMapping::toImagePart(
    const ContentPart& part) {
  if (part.type != ContentPartType::IMAGE) return std::nullopt;

  // Path takes priority over blob.
  if (part.image_url.has_value() && !part.image_url->empty()) {
    return nlohmann::ordered_json{{"type", "image"},
                                  {"path", urlToPath(*part.image_url)}};
  }
  if (part.image_bytes.has_value()) {
    return bytesToBlobJson(*part.image_bytes, "image");
  }

  std::cerr << "LiteRtLmMultimodalMapping::toImagePart: IMAGE part has neither "
               "imageUrl nor imageBytes\n";
  return std::nullopt;
}

std::optional<nlohmann::ordered_json> LiteRtLmMultimodalMapping::toAudioPart(
    const ContentPart& part) {
  if (part.type != ContentPartType::AUDIO) return std::nullopt;

  // Path takes priority over blob.
  if (part.audio_url.has_value() && !part.audio_url->empty()) {
    return nlohmann::ordered_json{{"type", "audio"},
                                  {"path", urlToPath(*part.audio_url)}};
  }
  if (part.audio_bytes.has_value()) {
    return bytesToBlobJson(*part.audio_bytes, "audio");
  }

  std::cerr << "LiteRtLmMultimodalMapping::toAudioPart: AUDIO part has neither "
               "audioUrl nor audioBytes\n";
  return std::nullopt;
}

bool LiteRtLmMultimodalMapping::isMultimodal(const ContentPart& part) {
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

}  // namespace cortexkernel::litertlm

#endif  // CK_WITH_LITERTLM
