#pragma once

#include <cstdint>
#include <string>
#include <vector>

namespace edgekernel::core::ai {

// RFC 4648 base64 (no line breaks). Used by ContentPartBuilder for embedded
// media.
std::string base64Encode(const std::vector<uint8_t>& bytes);

// Decodes standard base64 (with optional padding). Returns empty vector on
// invalid input.
std::vector<uint8_t> base64Decode(const std::string& encoded);

}  // namespace edgekernel::core::ai
