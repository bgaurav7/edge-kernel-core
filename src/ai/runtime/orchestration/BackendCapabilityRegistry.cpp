#include "BackendCapabilityRegistry.h"
#include <algorithm>

namespace cortexkernel::ai::runtime {

void BackendCapabilityRegistry::registerAdapter(std::shared_ptr<IBackendAdapter> adapter) {
  if (!adapter) return;
  std::lock_guard<std::mutex> lock(mutex_);
  adapters_[adapter->backendId()] = std::move(adapter);
}

void BackendCapabilityRegistry::unregisterAdapter(const std::string& backendId) {
  std::lock_guard<std::mutex> lock(mutex_);
  adapters_.erase(backendId);
}

void BackendCapabilityRegistry::clear() {
  std::lock_guard<std::mutex> lock(mutex_);
  adapters_.clear();
}

std::shared_ptr<IBackendAdapter> BackendCapabilityRegistry::getAdapter(
    const std::string& backendId) const {
  std::lock_guard<std::mutex> lock(mutex_);
  auto it = adapters_.find(backendId);
  return (it != adapters_.end()) ? it->second : nullptr;
}

std::vector<std::shared_ptr<IBackendAdapter>> 
BackendCapabilityRegistry::findAdaptersForExtension(const std::string& extension) const {
  std::vector<std::shared_ptr<IBackendAdapter>> found;
  std::lock_guard<std::mutex> lock(mutex_);
  for (const auto& [id, adapter] : adapters_) {
    const auto& ext_list = adapter->capabilities().supported_extensions;
    if (std::find(ext_list.begin(), ext_list.end(), extension) != ext_list.end()) {
      found.push_back(adapter);
    }
  }
  return found;
}

std::vector<std::shared_ptr<IBackendAdapter>> 
BackendCapabilityRegistry::getAllAdapters() const {
  std::vector<std::shared_ptr<IBackendAdapter>> all;
  std::lock_guard<std::mutex> lock(mutex_);
  all.reserve(adapters_.size());
  for (const auto& [id, adapter] : adapters_) {
    all.push_back(adapter);
  }
  return all;
}

}  // namespace cortexkernel::ai::runtime
