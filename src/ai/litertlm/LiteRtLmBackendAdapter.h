#pragma once

#include <memory>
#include <string>
#include "ai/runtime/interfaces/BackendInterfaces.h"
#include "ai/runtime/interfaces/RuntimeRequestResponse.h"
#include "ai/runtime/orchestration/BackendCapabilities.h"

namespace cortexkernel::litertlm {

#ifdef CK_WITH_LITERTLM
class LiteRtLmEngine;

namespace runtime = ::cortexkernel::ai::runtime;

class LiteRtLmBackendModel : public runtime::IBackendModel {
 public:
  explicit LiteRtLmBackendModel(std::shared_ptr<LiteRtLmEngine> engine);
  ~LiteRtLmBackendModel() override;
  
  std::string modelId() const override;
  size_t memoryUsageBytes() const override;
  
  std::shared_ptr<LiteRtLmEngine> engine() const { return engine_; }

 private:
  std::shared_ptr<LiteRtLmEngine> engine_;
};

class LiteRtLmBackendAdapter : public runtime::IBackendAdapter {
 public:
  LiteRtLmBackendAdapter();
  ~LiteRtLmBackendAdapter() override = default;

  std::string backendId() const override { return "litertlm"; }
  const runtime::BackendCapabilities& capabilities() const override { return caps_; }
  
  std::shared_ptr<runtime::IBackendModel> loadModel(
      const std::string& modelPath, const runtime::RuntimeRequest& request) override;
  std::shared_ptr<runtime::IBackendSession> createSession(
      std::shared_ptr<runtime::IBackendModel> model) override;

 private:
  runtime::BackendCapabilities caps_;
};
#endif

}  // namespace cortexkernel::litertlm
