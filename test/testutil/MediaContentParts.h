#pragma once

#include <cortexkernel/core/ai/ContentPartBuilder.h>

#include <cstdint>
#include <fstream>
#include <string>
#include <vector>

namespace TestUtil {

namespace ai = ::cortexkernel::core::ai;

inline std::vector<int8_t> readFileBytes(const std::string& path) {
  std::ifstream f(path, std::ios::binary);
  if (!f) {
    return {};
  }
  return std::vector<int8_t>(std::istreambuf_iterator<char>(f),
                             std::istreambuf_iterator<char>());
}

inline ai::ContentPart imagePartFromFile(
    const std::string& path, const std::string& mime = "image/jpeg") {
  return ai::ContentPartBuilder::from_image_bytes(
      readFileBytes(path), mime);
}

inline ai::ContentPart audioPartFromFile(
    const std::string& path, const std::string& mime = "audio/wav") {
  return ai::ContentPartBuilder::from_audio_bytes(
      readFileBytes(path), mime);
}

}  // namespace TestUtil
