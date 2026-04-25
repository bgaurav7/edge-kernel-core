#pragma once

#include <com/cortexswarm/cortexkernel/ai/litert/LiteRtSettings.h>

#include <memory>
#include <string>

#ifdef CORTEX_WITH_LITERT_LM
#include "runtime/engine/engine.h"
#endif

namespace cortexkernel::litert {

struct EngineConfig {
  std::string modelPath;
  com::cortexswarm::cortexkernel::ai::litert::LiteRtAccelerator accelerator =
      com::cortexswarm::cortexkernel::ai::litert::LiteRtAccelerator::AUTO;
  bool enableVision = false;
  bool enableAudio = false;
  com::cortexswarm::cortexkernel::ai::litert::LiteRtAccelerator visionAccelerator =
      com::cortexswarm::cortexkernel::ai::litert::LiteRtAccelerator::GPU;
  com::cortexswarm::cortexkernel::ai::litert::LiteRtAccelerator audioAccelerator =
      com::cortexswarm::cortexkernel::ai::litert::LiteRtAccelerator::CPU;
  int waitTimeoutSeconds = 30;
};

#ifdef CORTEX_WITH_LITERT_LM
class LiteRtEngine {
 public:
  explicit LiteRtEngine(const EngineConfig& config);

  litert::lm::Engine& engine();
  const EngineConfig& config() const { return config_; }

  LiteRtEngine(const LiteRtEngine&) = delete;
  LiteRtEngine& operator=(const LiteRtEngine&) = delete;

 private:
  EngineConfig config_;
  std::unique_ptr<litert::lm::Engine> engine_;
};
#endif

}  // namespace cortexkernel::litert
