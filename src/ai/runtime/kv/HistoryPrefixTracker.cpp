#include "HistoryPrefixTracker.h"

#include <cortexkernel/core/ai/ChatMessage.h>
#include <cortexkernel/core/ai/ContentPart.h>

#include <functional>

namespace cortexkernel::ai::runtime {

namespace ai = ::cortexkernel::core::ai;

namespace {
inline void mixHash(std::size_t& h, std::size_t v) noexcept {
  static constexpr std::size_t kPhi = 0x9e3779b97f4a7c15ULL;
  h ^= v + kPhi + (h << 6) + (h >> 2);
}
}

std::size_t HistoryPrefixTracker::fingerprint(const ai::ChatMessage& msg) {
  std::size_t h = std::hash<int>{}(static_cast<int>(msg.role));
  for (const auto& part : msg.parts) {
    mixHash(h, std::hash<int>{}(static_cast<int>(part.type)));
    mixHash(h, std::hash<std::string>{}(part.text.value_or(std::string{})));
    if (part.data) {
      mixHash(h, std::hash<std::string>{}(*part.data));
    }
    if (part.mime_type) {
      mixHash(h, std::hash<std::string>{}(*part.mime_type));
    }
  }
  if (msg.name) {
    mixHash(h, std::hash<std::string>{}(*msg.name));
  }
  for (const auto& tr : msg.tool_results) {
    mixHash(h, std::hash<std::string>{}(tr.name));
    mixHash(h, std::hash<std::string>{}(tr.result));
  }
  return h;
}

PrefixDiffResult HistoryPrefixTracker::diff(
    const std::vector<ai::ChatMessage>& incoming) const {
  if (fingerprints_.empty()) {
    return {PrefixDiffKind::FIRST_CALL, {}};
  }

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

void HistoryPrefixTracker::update(
    const std::vector<ai::ChatMessage>& history) {
  fingerprints_.clear();
  fingerprints_.reserve(history.size());
  for (const auto& msg : history) {
    fingerprints_.push_back(fingerprint(msg));
  }
  backend_history_boundary_ = fingerprints_.size();
}

void HistoryPrefixTracker::reset() {
  fingerprints_.clear();
  backend_history_boundary_ = 0;
}

std::size_t HistoryPrefixTracker::fingerprintDumpedMessage(
    const std::string& dumpedMsg) {
  return std::hash<std::string>{}(dumpedMsg);
}

void HistoryPrefixTracker::syncFromSerializedHistory(
    const std::vector<std::string>& serializedMsgs) {
  fingerprints_.clear();
  fingerprints_.reserve(serializedMsgs.size());
  for (const auto& msg : serializedMsgs) {
    fingerprints_.push_back(fingerprintDumpedMessage(msg));
  }
  backend_history_boundary_ = fingerprints_.size();
}

PrefixDiffResult HistoryPrefixTracker::diffWithSerializedHistory(
    const std::vector<ai::ChatMessage>& incoming,
    const std::vector<std::string>& serializedIncoming) const {
  if (backend_history_boundary_ == 0 && fingerprints_.empty()) {
    return {PrefixDiffKind::FIRST_CALL, {}};
  }

  if (incoming.size() <= backend_history_boundary_ ||
      serializedIncoming.size() < backend_history_boundary_) {
    return {PrefixDiffKind::RECREATION, {}};
  }

  for (std::size_t i = 0; i < backend_history_boundary_; ++i) {
    if (fingerprintDumpedMessage(serializedIncoming[i]) != fingerprints_[i]) {
      return {PrefixDiffKind::RECREATION, {}};
    }
  }

  std::vector<ai::ChatMessage> newMsgs(
      incoming.begin() + static_cast<std::ptrdiff_t>(backend_history_boundary_),
      incoming.end());
  return {PrefixDiffKind::EXTENSION, std::move(newMsgs)};
}

}  // namespace cortexkernel::ai::runtime
