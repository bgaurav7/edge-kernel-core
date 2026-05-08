#pragma once

#ifdef CK_WITH_LITERTLM

#include <string>

namespace cortexkernel::litertlm {

// Result of stripping think blocks from a raw model response.
struct PostProcessedResponse {
  std::string text;     // content with think blocks removed
  std::string thinking; // concatenated think-block content (empty if none found)
};

// Strips all `startToken…endToken` blocks from `raw`, returning the clean
// text and the concatenated thinking content separately.
//
// Used as a fallback when thinking channels were not configured at session
// level (e.g. AUTO family detection, pre-existing conversations) and the
// model emits think blocks in the content field anyway.
//
// If startToken or endToken is empty, returns `raw` unchanged with empty thinking.
PostProcessedResponse stripThinkBlocks(const std::string& raw,
                                        const std::string& startToken,
                                        const std::string& endToken);

}  // namespace cortexkernel::litertlm

#endif  // CK_WITH_LITERTLM
