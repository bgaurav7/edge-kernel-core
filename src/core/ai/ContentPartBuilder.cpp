#include "Base64.h"

#include <cortexkernel/core/ai/ContentPartBuilder.h>
#include <cortexkernel/core/ai/ContentPart.h>
#include <cortexkernel/core/ai/ContentPartType.h>

namespace cortexkernel::core::ai {

namespace {

std::vector<uint8_t> toBytes(const std::vector<int8_t>& bytes) {
  std::vector<uint8_t> out;
  out.reserve(bytes.size());
  for (int8_t b : bytes) {
    out.push_back(static_cast<uint8_t>(b));
  }
  return out;
}

ContentPart partWithEncodedPayload(ContentPartType type,
                                   const std::vector<int8_t>& bytes,
                                   const std::string& mime_type) {
  ContentPart part;
  part.type = type;
  part.data = base64Encode(toBytes(bytes));
  part.mime_type = mime_type;
  return part;
}

}  // namespace

ContentPart ContentPartBuilder::from_text(const std::string& text) {
  ContentPart part;
  part.type = ContentPartType::TEXT;
  part.text = text;
  return part;
}

ContentPart ContentPartBuilder::from_image_bytes(const std::vector<int8_t>& bytes,
                                                 const std::string& mime_type) {
  if (bytes.empty() || mime_type.empty()) {
    ContentPart part;
    part.type = ContentPartType::IMAGE;
    return part;
  }
  return partWithEncodedPayload(ContentPartType::IMAGE, bytes, mime_type);
}

ContentPart ContentPartBuilder::from_audio_bytes(const std::vector<int8_t>& bytes,
                                                 const std::string& mime_type) {
  if (bytes.empty() || mime_type.empty()) {
    ContentPart part;
    part.type = ContentPartType::AUDIO;
    return part;
  }
  return partWithEncodedPayload(ContentPartType::AUDIO, bytes, mime_type);
}

}  // namespace cortexkernel::core::ai
