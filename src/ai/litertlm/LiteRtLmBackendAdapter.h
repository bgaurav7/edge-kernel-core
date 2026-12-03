#pragma once

#include <memory>
#include <string>

#include "LiteRtLmEnginePool.h"
#include "ai/runtime/interfaces/BackendInterfaces.h"

namespace edgekernel::litertlm {

class LiteRtLmEngine;

// Single-backend adapter for LiteRT-LM.
// Owns the engine pool; all model loading and session creation goes through
// here.
class LiteRtLmBackendAdapter : public edgekernel::ai::runtime::IBackendAdapter {
 public:
  LiteRtLmBackendAdapter();
  ~LiteRtLmBackendAdapter() override = default;

  std::string backendId() const override { return "litertlm"; }

  // Acquires a cached engine (or loads one) and returns an IBackendSession.
  std::shared_ptr<edgekernel::ai::runtime::IBackendSession> createSession(
      const std::string& modelPath,
      const edgekernel::ai::runtime::RuntimeRequest& request) override;

  size_t loadedModelCount() const override;

 private:
  static std::shared_ptr<LiteRtLmEngine> loadEngine(
      const std::string& modelPath,
      const edgekernel::ai::runtime::RuntimeRequest& request);

  LiteRtLmEnginePool pool_;
};

}  // namespace edgekernel::litertlm
