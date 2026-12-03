#pragma once

#include <edgekernel/core/ai/StreamingCallback.h>

#include <memory>
#include <string>

#include "../interfaces/BackendInterfaces.h"

namespace edgekernel::ai::runtime {

/**
 * Unified submission helper for connectors.
 * Handles child scope creation and scheduler submission.
 */
class InferenceSubmission {
 public:
  static bool submitStreaming(
      std::shared_ptr<IInferenceJob> job, const std::string& session_id,
      const std::shared_ptr<::edgekernel::core::ai::StreamingCallback>&
          listener);
};

}  // namespace edgekernel::ai::runtime
