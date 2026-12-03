#include "ModelOrchestrator.h"

#include <algorithm>

namespace edgekernel::ai::runtime {

void ModelOrchestrator::registerAdapter(
    std::shared_ptr<IBackendAdapter> adapter, BackendCapabilities caps) {
  caps.backendId = adapter->backendId();
  std::lock_guard<std::mutex> lock(mutex_);
  // Replace if already registered (allows re-registration after reset).
  for (auto& entry : adapters_) {
    if (entry.capabilities.backendId == caps.backendId) {
      entry.adapter = std::move(adapter);
      entry.capabilities = std::move(caps);
      return;
    }
  }
  adapters_.push_back({std::move(adapter), caps});
}

void ModelOrchestrator::unregisterAdapter(const std::string& backendId) {
  std::lock_guard<std::mutex> lock(mutex_);
  adapters_.erase(std::remove_if(adapters_.begin(), adapters_.end(),
                                 [&](const AdapterEntry& e) {
                                   return e.capabilities.backendId == backendId;
                                 }),
                  adapters_.end());
}

int ModelOrchestrator::calculateMatchScore(const BackendCapabilities& caps,
                                           const RoutingRequest& req) const {
  // Disqualify immediately on any missing required capability.
  if (req.requiresVision && !caps.supportsVision) return -1;
  if (req.requiresAudio && !caps.supportsAudio) return -1;
  if (req.requiresEmbeddings && !caps.supportsEmbeddings) return -1;
  if (req.requiresStreaming && !caps.supportsStreaming) return -1;
  if (req.requiresStructuredOutput && !caps.supportsStructuredOutput) return -1;
  if (req.requiresTools && !caps.supportsTools) return -1;
  if (req.requiresThinking && !caps.supportsThinking) return -1;

  // Score positively for each optional capability the adapter has.
  int score = 0;
  if (caps.supportsVision) ++score;
  if (caps.supportsAudio) ++score;
  if (caps.supportsEmbeddings) ++score;
  if (caps.supportsStreaming) ++score;
  if (caps.supportsStructuredOutput) ++score;
  if (caps.supportsTools) ++score;
  if (caps.supportsThinking) ++score;

  // Prefer adapters that explicitly declare model format compatibility.
  if (!caps.supportedModelExtensions.empty() && !req.modelPath.empty()) {
    const auto& path = req.modelPath;
    for (const auto& ext : caps.supportedModelExtensions) {
      if (path.size() >= ext.size() &&
          path.compare(path.size() - ext.size(), ext.size(), ext) == 0) {
        score += 10;
        break;
      }
    }
  }

  return score;
}

std::shared_ptr<IBackendAdapter> ModelOrchestrator::selectAdapter(
    const RoutingRequest& req) const {
  std::lock_guard<std::mutex> lock(mutex_);
  std::shared_ptr<IBackendAdapter> best;
  int best_score = -1;

  for (const auto& entry : adapters_) {
    int score = calculateMatchScore(entry.capabilities, req);
    if (score >= 0 && score > best_score) {
      best_score = score;
      best = entry.adapter;
    }
  }
  return best;
}

std::shared_ptr<IBackendAdapter> ModelOrchestrator::primaryAdapter() const {
  std::lock_guard<std::mutex> lock(mutex_);
  if (adapters_.empty()) return nullptr;
  return adapters_.front().adapter;
}

size_t ModelOrchestrator::adapterCount() const {
  std::lock_guard<std::mutex> lock(mutex_);
  return adapters_.size();
}

bool ModelOrchestrator::hasAdapters() const {
  std::lock_guard<std::mutex> lock(mutex_);
  return !adapters_.empty();
}

}  // namespace edgekernel::ai::runtime
