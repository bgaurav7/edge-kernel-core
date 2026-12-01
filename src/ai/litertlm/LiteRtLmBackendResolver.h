#pragma once

#ifdef LITEKERNEL_WITH_LITERTLM

#include <optional>
#include <vector>

#include "LiteRtLmEngineConfig.h"
#include "LiteRtLmModelCapabilities.h"
#include "absl/status/statusor.h"
#include "runtime/executor/executor_settings_base.h"

namespace litekernel::litertlm {

// Ordered text-backend fallback chain and the resolved vision/audio backends.
// visionBackend == nullopt means: don't load a vision executor (model has no
// vision section or enableVision=false).  Same for audioBackend.
struct ResolvedBackends {
  std::vector<::litert::lm::Backend> textChain;
  std::optional<::litert::lm::Backend> visionBackend;
  std::optional<::litert::lm::Backend> audioBackend;
};

// Probes EngineSettings::CreateDefault (lightweight, no model loading) to
// determine which modality sections are present in the .litertlm file and to
// read the context-window size from LlmMetadata.
//
// Always succeeds; on partial failures caps fields default to false/0.
ModelCapabilities detectModelCapabilities(const std::string& modelPath);

// Converts EngineConfig + detected capabilities into a concrete execution plan:
//  - textChain  : ordered list of text backends to try (e.g. [GPU, CPU])
//  - visionBackend : nullopt when model has no vision or enableVision=false
//  - audioBackend  : nullopt when model has no audio or enableAudio=false;
//                    always CPU when set (LiteRT-LM has no GPU audio path)
ResolvedBackends resolveBackends(const EngineConfig& config,
                                 const ModelCapabilities& caps);

}  // namespace litekernel::litertlm

#endif  // LITEKERNEL_WITH_LITERTLM
