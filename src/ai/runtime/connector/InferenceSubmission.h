#pragma once

#include <memory>
#include <string>
#include <litekernel/core/ai/StreamingCallback.h>
#include "../interfaces/BackendInterfaces.h"

namespace litekernel::ai::runtime {

/**
 * Unified submission helper for connectors.
 * Handles child scope creation and scheduler submission.
 */
class InferenceSubmission {
 public:
  static bool submitStreaming(
      std::shared_ptr<IInferenceJob> job,
      const std::string& session_id,
      const std::shared_ptr<::litekernel::core::ai::StreamingCallback>& listener);
};

}  // namespace litekernel::ai::runtime
