#include "LiteRtLmResponsePostProcessor.h"

#ifdef CK_WITH_LITERTLM

namespace cortexkernel::litertlm {

PostProcessedResponse stripThinkBlocks(const std::string& raw,
                                        const std::string& startToken,
                                        const std::string& endToken) {
  if (startToken.empty() || endToken.empty()) {
    return {raw, {}};
  }

  PostProcessedResponse out;
  std::string& text    = out.text;
  std::string& thinking = out.thinking;

  std::size_t pos = 0;
  while (pos < raw.size()) {
    auto startPos = raw.find(startToken, pos);
    if (startPos == std::string::npos) {
      text += raw.substr(pos);
      break;
    }
    // Append text before the think block.
    text += raw.substr(pos, startPos - pos);

    auto contentStart = startPos + startToken.size();
    auto endPos = raw.find(endToken, contentStart);
    if (endPos == std::string::npos) {
      // Unclosed think block: treat everything after startToken as thinking.
      thinking += raw.substr(contentStart);
      break;
    }
    thinking += raw.substr(contentStart, endPos - contentStart);
    pos = endPos + endToken.size();
  }

  return out;
}

}  // namespace cortexkernel::litertlm

#endif  // CK_WITH_LITERTLM
