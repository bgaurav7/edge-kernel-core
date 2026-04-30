#include "LiteRtLmHistoryTracker.h"

#include <com/cortexswarm/cortexkernel/core/ChatRole.h>
#include <com/cortexswarm/cortexkernel/core/ContentPartType.h>

#include <functional>

namespace cortexkernel::litertlm {

namespace {

void mixHash(std::size_t& h, std::size_t v) {
  static constexpr std::size_t kPhi = 0x9e3779b97f4a7c15ULL;
  h ^= v + kPhi + (h << 6) + (h >> 2);
}

}  // namespace

std::size_t LiteRtLmHistoryTracker::fingerprint(
    const com::cortexswarm::cortexkernel::core::ChatMessage& msg) {
  std::size_t h = std::hash<int>{}(static_cast<int>(msg.role));
  for (const auto& part : msg.parts) {
    mixHash(h, std::hash<int>{}(static_cast<int>(part.type)));
    // Treat absent text the same as empty string: mobile SDKs may not preserve
    // the distinction, and both mean "no text content" semantically.
    mixHash(h, std::hash<std::string>{}(part.text.value_or(std::string{})));
    if (part.image_url) {
      mixHash(h, std::hash<std::string>{}(*part.image_url));
    }
    if (part.image_bytes) {
      std::size_t bh = part.image_bytes->size();
      for (int8_t b : *part.image_bytes) {
        mixHash(bh, static_cast<std::size_t>(static_cast<uint8_t>(b)));
      }
      mixHash(h, bh);
    }
    if (part.binary_bytes) {
      std::size_t bh = part.binary_bytes->size();
      for (int8_t b : *part.binary_bytes) {
        mixHash(bh, static_cast<std::size_t>(static_cast<uint8_t>(b)));
      }
      mixHash(h, bh);
    }
  }
  if (msg.name) {
    mixHash(h, std::hash<std::string>{}(*msg.name));
  }
  // Include tool results so different tool responses are distinguishable even
  // when both have the same role+parts fingerprint.
  for (const auto& tr : msg.tool_results) {
    mixHash(h, std::hash<std::string>{}(tr.name));
    mixHash(h, std::hash<std::string>{}(tr.result));
  }
  return h;
}

PrefixDiffResult LiteRtLmHistoryTracker::diff(
    const std::vector<com::cortexswarm::cortexkernel::core::ChatMessage>& incoming) const {
  PrefixDiffResult r;

  if (fingerprints_.empty()) {
    r.kind = PrefixDiffKind::FIRST_CALL;
    if (incoming.size() > 1) {
      r.replayHistory.assign(incoming.begin(), incoming.end() - 1);
    }
    return r;
  }

  // EXTENSION: exactly one new message beyond the fully-matching cached prefix.
  if (incoming.size() == fingerprints_.size() + 1) {
    bool match = true;
    for (std::size_t i = 0; i < fingerprints_.size(); ++i) {
      if (fingerprint(incoming[i]) != fingerprints_[i]) {
        match = false;
        break;
      }
    }
    if (match) {
      r.kind = PrefixDiffKind::EXTENSION;
      r.newMessages = {incoming.back()};
      return r;
    }
  }

  r.kind = PrefixDiffKind::RECREATION;
  if (incoming.size() > 1) {
    r.replayHistory.assign(incoming.begin(), incoming.end() - 1);
  }
  return r;
}

void LiteRtLmHistoryTracker::update(
    const std::vector<com::cortexswarm::cortexkernel::core::ChatMessage>& history) {
  fingerprints_.clear();
  fingerprints_.reserve(history.size());
  for (const auto& msg : history) {
    fingerprints_.push_back(fingerprint(msg));
  }
}

void LiteRtLmHistoryTracker::reset() { fingerprints_.clear(); }

}  // namespace cortexkernel::litertlm
