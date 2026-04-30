#pragma once

#include <com/cortexswarm/cortexkernel/ai/litertlm/LiteRtLmSettings.h>
#include <string>

namespace cortexkernel::litertlm {

struct EngineConfig {
  std::string modelPath;
  com::cortexswarm::cortexkernel::ai::litertlm::LiteRtLmAccelerator accelerator =
      com::cortexswarm::cortexkernel::ai::litertlm::LiteRtLmAccelerator::AUTO;
  bool allowFallback = true;
  bool enableVision = false;
  bool enableAudio = false;
  com::cortexswarm::cortexkernel::ai::litertlm::LiteRtLmAccelerator visionAccelerator =
      com::cortexswarm::cortexkernel::ai::litertlm::LiteRtLmAccelerator::GPU;
  com::cortexswarm::cortexkernel::ai::litertlm::LiteRtLmAccelerator audioAccelerator =
      com::cortexswarm::cortexkernel::ai::litertlm::LiteRtLmAccelerator::CPU;
  int waitTimeoutSeconds = 30;
};

}  // namespace cortexkernel::litertlm
