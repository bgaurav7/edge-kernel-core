#include "LiteRtLmHistoryTracker.h"

#include <com/cortexswarm/cortexkernel/core/ChatRole.h>
#include <com/cortexswarm/cortexkernel/core/ContentPartType.h>

#include <functional>

#ifdef CK_WITH_LITERTLM
#include "LiteRtLmChatMapping.h"
#endif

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
  if (fingerprints_.empty()) {
    return {PrefixDiffKind::FIRST_CALL, {}};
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
      return {PrefixDiffKind::EXTENSION, {incoming.back()}};
    }
  }

  return {PrefixDiffKind::RECREATION, {}};
}

void LiteRtLmHistoryTracker::update(
    const std::vector<com::cortexswarm::cortexkernel::core::ChatMessage>& history) {
  fingerprints_.clear();
  fingerprints_.reserve(history.size());
  for (const auto& msg : history) {
    fingerprints_.push_back(fingerprint(msg));
  }
  litert_history_size_ = fingerprints_.size();
}

void LiteRtLmHistoryTracker::reset() {
  fingerprints_.clear();
  litert_history_size_ = 0;
}

#ifdef CK_WITH_LITERTLM

std::size_t LiteRtLmHistoryTracker::fingerprintLiteRtMessage(
    const ::litert::lm::Message& msg) {
  // Use the deterministic JSON dump of the ordered_json message as the
  // fingerprint source. dump() is stable for ordered_json.
  return std::hash<std::string>{}(msg.dump());
}

void LiteRtLmHistoryTracker::syncFromLiteRtHistory(
    const std::vector<::litert::lm::Message>& msgs) {
  fingerprints_.clear();
  fingerprints_.reserve(msgs.size());
  for (const auto& msg : msgs) {
    fingerprints_.push_back(fingerprintLiteRtMessage(msg));
  }
  litert_history_size_ = fingerprints_.size();
}

PrefixDiffResult LiteRtLmHistoryTracker::diffWithLiteRtConversion(
    const std::vector<com::cortexswarm::cortexkernel::core::ChatMessage>& incoming) const {
  // No cached state at all → FIRST_CALL.
  if (litert_history_size_ == 0 && fingerprints_.empty()) {
    return {PrefixDiffKind::FIRST_CALL, {}};
  }

  // Incoming must have more messages than are currently in the LiteRT-LM cache.
  if (incoming.size() <= litert_history_size_) {
    return {PrefixDiffKind::RECREATION, {}};
  }

  // Verify the prefix [0, litert_history_size_) matches by converting each
  // ChatMessage to a LiteRT-LM Message and fingerprinting it.
  for (std::size_t i = 0; i < litert_history_size_; ++i) {
    const auto lm_msg = ToLiteRtLmMessage(incoming[i]);
    if (fingerprintLiteRtMessage(lm_msg) != fingerprints_[i]) {
      return {PrefixDiffKind::RECREATION, {}};
    }
  }

  // Prefix matches — the new messages are everything beyond the cached boundary.
  std::vector<com::cortexswarm::cortexkernel::core::ChatMessage> newMsgs(
      incoming.begin() + static_cast<std::ptrdiff_t>(litert_history_size_),
      incoming.end());
  return {PrefixDiffKind::EXTENSION, std::move(newMsgs)};
}

#endif  // CK_WITH_LITERTLM

}  // namespace cortexkernel::litertlm
