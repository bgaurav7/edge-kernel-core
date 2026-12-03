#include "Base64.h"

#include <cctype>

namespace edgekernel::core::ai {

namespace {

int decodeChar(unsigned char c) {
  if (c >= 'A' && c <= 'Z') return c - 'A';
  if (c >= 'a' && c <= 'z') return c - 'a' + 26;
  if (c >= '0' && c <= '9') return c - '0' + 52;
  if (c == '+') return 62;
  if (c == '/') return 63;
  return -1;
}

}  // namespace

std::string base64Encode(const std::vector<uint8_t>& bytes) {
  static const char kTable[] =
      "ABCDEFGHIJKLMNOPQRSTUVWXYZabcdefghijklmnopqrstuvwxyz0123456789+/";
  std::string out;
  out.reserve(((bytes.size() + 2) / 3) * 4);

  size_t i = 0;
  while (i + 2 < bytes.size()) {
    const uint32_t v = (static_cast<uint32_t>(bytes[i]) << 16) |
                       (static_cast<uint32_t>(bytes[i + 1]) << 8) |
                       static_cast<uint32_t>(bytes[i + 2]);
    out.push_back(kTable[(v >> 18) & 0x3f]);
    out.push_back(kTable[(v >> 12) & 0x3f]);
    out.push_back(kTable[(v >> 6) & 0x3f]);
    out.push_back(kTable[v & 0x3f]);
    i += 3;
  }

  const size_t rem = bytes.size() - i;
  if (rem == 1) {
    const uint32_t v = static_cast<uint32_t>(bytes[i]) << 16;
    out.push_back(kTable[(v >> 18) & 0x3f]);
    out.push_back(kTable[(v >> 12) & 0x3f]);
    out.push_back('=');
    out.push_back('=');
  } else if (rem == 2) {
    const uint32_t v = (static_cast<uint32_t>(bytes[i]) << 16) |
                       (static_cast<uint32_t>(bytes[i + 1]) << 8);
    out.push_back(kTable[(v >> 18) & 0x3f]);
    out.push_back(kTable[(v >> 12) & 0x3f]);
    out.push_back(kTable[(v >> 6) & 0x3f]);
    out.push_back('=');
  }

  return out;
}

std::vector<uint8_t> base64Decode(const std::string& encoded) {
  std::vector<uint8_t> out;
  if (encoded.empty()) {
    return out;
  }

  std::vector<int> vals;
  vals.reserve(encoded.size());
  for (unsigned char c : encoded) {
    if (std::isspace(c)) {
      continue;
    }
    if (c == '=') {
      vals.push_back(-2);
      continue;
    }
    const int v = decodeChar(c);
    if (v < 0) {
      return {};
    }
    vals.push_back(v);
  }

  if (vals.empty() || (vals.size() % 4) != 0) {
    return {};
  }

  out.reserve((vals.size() / 4) * 3);
  for (size_t i = 0; i < vals.size(); i += 4) {
    const int a = vals[i];
    const int b = vals[i + 1];
    const int c = vals[i + 2];
    const int d = vals[i + 3];
    if (a < 0 || b < 0) {
      return {};
    }

    const uint32_t block = (static_cast<uint32_t>(a) << 18) |
                           (static_cast<uint32_t>(b) << 12) |
                           (static_cast<uint32_t>(c >= 0 ? c : 0) << 6) |
                           static_cast<uint32_t>(d >= 0 ? d : 0);

    out.push_back(static_cast<uint8_t>((block >> 16) & 0xff));
    if (c >= 0) {
      out.push_back(static_cast<uint8_t>((block >> 8) & 0xff));
    }
    if (d >= 0) {
      out.push_back(static_cast<uint8_t>(block & 0xff));
    }
  }

  return out;
}

}  // namespace edgekernel::core::ai
