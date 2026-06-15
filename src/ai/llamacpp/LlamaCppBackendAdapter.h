#pragma once

#include <memory>
#include <string>
#include "ai/runtime/interfaces/BackendInterfaces.h"
#include "ai/runtime/orchestration/BackendCapabilities.h"
#include "ai/runtime/interfaces/RuntimeRequestResponse.h"

namespace cortexkernel::ai::llamacpp {

namespace runtime = ::cortexkernel::ai::runtime;

class LlamaCppBackendModel : public runtime::IBackendModel {
 public:
  explicit LlamaCppBackendModel(std::string path) : path_(std::move(path)) {}
  std::string modelId() const override { return path_; }
  size_t memoryUsageBytes() const override { return 1024 * 1024 * 10; } // Stub 10MB
 private:
  std::string path_;
};

class LlamaCppBackendAdapter : public runtime::IBackendAdapter {
 public:
  LlamaCppBackendAdapter();
  ~LlamaCppBackendAdapter() override = default;

  std::string backendId() const override { return "llamacpp"; }
  const runtime::BackendCapabilities& capabilities() const override { return caps_; }
  
  std::shared_ptr<runtime::IBackendModel> loadModel(
      const std::string& modelPath, const runtime::RuntimeRequest& request) override;
  
  std::shared_ptr<runtime::IBackendSession> createSession(
      std::shared_ptr<runtime::IBackendModel> model) override;

 private:
  runtime::BackendCapabilities caps_;
};

}  // namespace cortexkernel::ai::llamacpp
