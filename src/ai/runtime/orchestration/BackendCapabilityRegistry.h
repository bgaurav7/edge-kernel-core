#pragma once

#include <memory>
#include <mutex>
#include <string>
#include <unordered_map>
#include <vector>
#include "../interfaces/BackendInterfaces.h"
#include "BackendCapabilities.h"

namespace cortexkernel::ai::runtime {

/**
 * BackendCapabilityRegistry: Central registry for all inference backends.
 * Backends register their adapters here during initialization.
 */
class BackendCapabilityRegistry {
 public:
  BackendCapabilityRegistry() = default;

  void registerAdapter(std::shared_ptr<IBackendAdapter> adapter);
  void unregisterAdapter(const std::string& backendId);
  void clear();

  std::shared_ptr<IBackendAdapter> getAdapter(const std::string& backendId) const;
  
  // Finds all adapters that support a specific file extension.
  std::vector<std::shared_ptr<IBackendAdapter>> findAdaptersForExtension(
      const std::string& extension) const;

  // Returns all registered adapters.
  std::vector<std::shared_ptr<IBackendAdapter>> getAllAdapters() const;

 private:
  mutable std::mutex mutex_;
  std::unordered_map<std::string, std::shared_ptr<IBackendAdapter>> adapters_;
};

}  // namespace cortexkernel::ai::runtime
