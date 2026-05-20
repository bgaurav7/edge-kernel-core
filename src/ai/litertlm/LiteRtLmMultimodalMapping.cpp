#include "LiteRtLmMultimodalMapping.h"

#ifdef CK_WITH_LITERTLM

#include "LiteRtLmUtils.h"

#include <algorithm>
#include <fstream>
#include <iostream>

namespace cortexkernel::litertlm {

namespace {

using cortexkernel::core::ContentPart;
using cortexkernel::core::ContentPartType;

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

std::optional<std::string> LiteRtLmMultimodalMapping::validateWavFormat(
    const ContentPart& part) {
  if (part.type != ContentPartType::AUDIO) return std::nullopt;

  // RIFF/WAVE magic: bytes 0-3 = "RIFF", bytes 8-11 = "WAVE".
  // Bytes 4-7 are the file size and are not checked.
  auto isWavMagic = [](const uint8_t* b) -> bool {
    return b[0]=='R' && b[1]=='I' && b[2]=='F' && b[3]=='F'
        && b[8]=='W' && b[9]=='A' && b[10]=='V' && b[11]=='E';
  };

  if (part.audio_bytes.has_value()) {
    const auto& bytes = *part.audio_bytes;
    if (bytes.size() < 12) {
      return "AUDIO part audioBytes is too short to be a valid WAV file (< 12 bytes). "
             "Only 16 kHz mono PCM WAV is supported.";
    }
    const uint8_t hdr[12] = {
      static_cast<uint8_t>(bytes[0]),  static_cast<uint8_t>(bytes[1]),
      static_cast<uint8_t>(bytes[2]),  static_cast<uint8_t>(bytes[3]),
      0, 0, 0, 0,
      static_cast<uint8_t>(bytes[8]),  static_cast<uint8_t>(bytes[9]),
      static_cast<uint8_t>(bytes[10]), static_cast<uint8_t>(bytes[11])
    };
    if (!isWavMagic(hdr)) {
      return "AUDIO part audioBytes does not have a RIFF/WAVE header. "
             "Only 16 kHz mono PCM WAV is supported.";
    }
  } else if (part.audio_url.has_value() && !part.audio_url->empty()) {
    const std::string path = urlToPath(*part.audio_url);
    std::ifstream f(path, std::ios::binary);
    if (!f.is_open()) {
      return "AUDIO part audioUrl file not found or not readable: " + path;
    }
    uint8_t hdr[12] = {};
    f.read(reinterpret_cast<char*>(hdr), 12);
    if (f.gcount() < 12) {
      return "AUDIO part audioUrl file is too short to be a valid WAV file: " + path;
    }
    if (!isWavMagic(hdr)) {
      return "AUDIO part audioUrl file does not have a RIFF/WAVE header. "
             "Only 16 kHz mono PCM WAV is supported. File: " + path;
    }
  }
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

bool LiteRtLmMultimodalMapping::finalTurnHasProcessableContent(
    const std::vector<cortexkernel::core::ChatMessage>& history) {
  if (history.empty()) return false;
  const auto& msg = history.back();
  for (const auto& part : msg.parts) {
    switch (part.type) {
      case cortexkernel::core::ContentPartType::TEXT:
        if (part.text.has_value() && !part.text->empty()) return true;
        break;
      case cortexkernel::core::ContentPartType::IMAGE:
      case cortexkernel::core::ContentPartType::AUDIO:
        return true;
      default:
        break;
    }
  }
  return false;
}

}  // namespace cortexkernel::litertlm

#endif  // CK_WITH_LITERTLM
