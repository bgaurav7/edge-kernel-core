#include "RuntimeRequestLifecycle.h"

namespace cortexkernel::ai::runtime {

const char* toString(RequestState state) {
  switch (state) {
    case RequestState::CREATED: return "CREATED";
    case RequestState::QUEUED: return "QUEUED";
    case RequestState::PREFILL: return "PREFILL";
    case RequestState::DECODE: return "DECODE";
    case RequestState::STREAMING: return "STREAMING";
    case RequestState::COMPLETED: return "COMPLETED";
    case RequestState::FAILED: return "FAILED";
    case RequestState::CANCELLED: return "CANCELLED";
    default: return "UNKNOWN";
  }
}

}  // namespace cortexkernel::ai::runtime
