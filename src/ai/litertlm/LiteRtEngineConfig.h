#pragma once

#include <com/cortexswarm/cortexkernel/ai/litertlm/LiteRtSettings.h>
#include <string>

namespace cortexkernel::litertlm {

struct EngineConfig {
  std::string modelPath;
  com::cortexswarm::cortexkernel::ai::litertlm::LiteRtAccelerator accelerator =
      com::cortexswarm::cortexkernel::ai::litertlm::LiteRtAccelerator::AUTO;
  bool allowFallback = true;
  bool enableVision = false;
  bool enableAudio = false;
  com::cortexswarm::cortexkernel::ai::litertlm::LiteRtAccelerator visionAccelerator =
      com::cortexswarm::cortexkernel::ai::litertlm::LiteRtAccelerator::GPU;
  com::cortexswarm::cortexkernel::ai::litertlm::LiteRtAccelerator audioAccelerator =
      com::cortexswarm::cortexkernel::ai::litertlm::LiteRtAccelerator::CPU;
  int waitTimeoutSeconds = 30;
};

}  // namespace cortexkernel::litertlm
