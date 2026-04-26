#pragma once

#include <com/cortexswarm/cortexkernel/ai/litertlm/LiteRtSettings.h>

#include <memory>
#include <string>

#ifdef CK_WITH_LITERTLM
#include "runtime/engine/engine.h"  // ::litert::lm::Engine
#endif

namespace cortexkernel::litertlm {

struct EngineConfig {
  std::string modelPath;
  // Runtime toggle: set to GPU to attempt GPU execution on supported hosts.
  com::cortexswarm::cortexkernel::ai::litertlm::LiteRtAccelerator accelerator =
      com::cortexswarm::cortexkernel::ai::litertlm::LiteRtAccelerator::AUTO;
  // If true, a failed GPU initialization retries once with CPU.
  bool allowFallback = true;
  bool enableVision = false;
  bool enableAudio = false;
  com::cortexswarm::cortexkernel::ai::litertlm::LiteRtAccelerator visionAccelerator =
      com::cortexswarm::cortexkernel::ai::litertlm::LiteRtAccelerator::GPU;
  com::cortexswarm::cortexkernel::ai::litertlm::LiteRtAccelerator audioAccelerator =
      com::cortexswarm::cortexkernel::ai::litertlm::LiteRtAccelerator::CPU;
  int waitTimeoutSeconds = 30;
};

#ifdef CK_WITH_LITERTLM
class LiteRtEngine {
 public:
  explicit LiteRtEngine(const EngineConfig& config);

  ::litert::lm::Engine& engine();
  const EngineConfig& config() const { return config_; }
  bool using_gpu_backend() const { return using_gpu_backend_; }

  LiteRtEngine(const LiteRtEngine&) = delete;
  LiteRtEngine& operator=(const LiteRtEngine&) = delete;

 private:
  EngineConfig config_;
  bool using_gpu_backend_ = false;
  std::unique_ptr<::litert::lm::Engine> engine_;
};
#endif

}  // namespace cortexkernel::litertlm
